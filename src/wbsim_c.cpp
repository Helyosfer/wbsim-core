// SPDX-License-Identifier: MIT
// Implementation of the C interface (include/wbsim/c/wbsim_c.h) on top of the header-only C++ library.
#define WBSIM_C_BUILDING
#include "wbsim/c/wbsim_c.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <string>
#include <vector>

#include "wbsim/BallisticCore.h"
#include "wbsim/io/scenario.h"
#include "wbsim/montecarlo.h"

#ifndef WBSIM_VERSION_STRING
#define WBSIM_VERSION_STRING "unknown"
#endif

struct wbsim_scenario {
    wb::io::Scenario sc;
};

namespace {

void SetError(char* err, size_t errlen, const std::string& msg) {
    if (!err || errlen == 0) return;
    const size_t n = std::min(errlen - 1, msg.size());
    std::memcpy(err, msg.data(), n);
    err[n] = '\0';
}

char* CopyString(const std::string& s) {
    char* out = static_cast<char*>(std::malloc(s.size() + 1));
    if (!out) return nullptr;
    std::memcpy(out, s.c_str(), s.size() + 1);
    return out;
}

wbsim_scenario* Load(const std::string& text, char* err, size_t errlen) {
    std::vector<wb::Issue> issues;
    auto* h = new wbsim_scenario();
    if (!wb::io::LoadScenario(text, h->sc, issues)) {
        std::string msg;
        for (const wb::Issue& i : issues)
            if (i.severity == wb::Severity::Error) msg += (msg.empty() ? "" : "\n") + wb::Format(i);
        SetError(err, errlen, msg.empty() ? "invalid scenario" : msg);
        delete h;
        return nullptr;
    }
    SetError(err, errlen, "");
    return h;
}

wbsim_stats Stats(const wb::mc::Stats& s, double scale = 1.0) {
    return {s.mean * scale, s.sd * scale,  s.min * scale, s.p05 * scale, s.p25 * scale,
            s.p50 * scale,  s.p75 * scale, s.p95 * scale, s.max * scale};
}

const wb::Core& SharedCore() {
    static const wb::Core core;
    return core;
}

}  // namespace

extern "C" {

int wbsim_abi_version(void) { return WBSIM_C_ABI_VERSION; }
const char* wbsim_version(void) { return WBSIM_VERSION_STRING; }

int wbsim_projectile_count(void) { return static_cast<int>(wb::io::ProjectilePresets().size()); }
const char* wbsim_projectile_name(int index) {
    const auto& v = wb::io::ProjectilePresets();
    return index >= 0 && index < static_cast<int>(v.size()) ? v[static_cast<size_t>(index)].name : nullptr;
}
const char* wbsim_projectile_description(int index) {
    const auto& v = wb::io::ProjectilePresets();
    return index >= 0 && index < static_cast<int>(v.size()) ? v[static_cast<size_t>(index)].description : nullptr;
}
int wbsim_tissue_count(void) { return static_cast<int>(wb::io::TissuePresets().size()); }
const char* wbsim_tissue_name(int index) {
    const auto& v = wb::io::TissuePresets();
    return index >= 0 && index < static_cast<int>(v.size()) ? v[static_cast<size_t>(index)].name : nullptr;
}

wbsim_scenario* wbsim_scenario_from_json(const char* json, char* err, size_t errlen) {
    if (!json) {
        SetError(err, errlen, "json is NULL");
        return nullptr;
    }
    try {
        return Load(json, err, errlen);
    } catch (const std::exception& e) {
        SetError(err, errlen, e.what());
        return nullptr;
    }
}

wbsim_scenario* wbsim_scenario_block(const char* projectile, double velocity_m_s, const char* tissue, double length_m,
                                     char* err, size_t errlen) {
    if (!projectile || !tissue) {
        SetError(err, errlen, "projectile and tissue must not be NULL");
        return nullptr;
    }
    if (!std::isfinite(velocity_m_s) || !std::isfinite(length_m)) {
        SetError(err, errlen, "velocity and length must be finite numbers");
        return nullptr;
    }
    try {
        // Built as a scenario document, so the block goes through exactly the same validation as a file.
        wb::json::Value p = wb::json::Value::Object();
        p.Set("preset", std::string(projectile));
        if (velocity_m_s > 0.0) p.Set("velocity", velocity_m_s);
        wb::json::Value layer = wb::json::Value::Object();
        layer.Set("tissue", std::string(tissue));
        layer.Set("thickness", length_m);
        wb::json::Value layers = wb::json::Value::Array();
        layers.Push(layer);
        wb::json::Value target = wb::json::Value::Object();
        target.Set("layers", layers);
        wb::json::Value doc = wb::json::Value::Object();
        doc.Set("wbsim_scenario", wb::io::kScenarioVersion);
        doc.Set("projectile", p);
        doc.Set("target", target);
        return Load(wb::json::Dump(doc, 0), err, errlen);
    } catch (const std::exception& e) {
        SetError(err, errlen, e.what());
        return nullptr;
    }
}

void wbsim_scenario_free(wbsim_scenario* scenario) { delete scenario; }

int wbsim_scenario_to_json(const wbsim_scenario* scenario, char** out_json) {
    if (!scenario || !out_json) return WBSIM_E_INVALID_ARGUMENT;
    try {
        *out_json = CopyString(wb::json::Dump(wb::io::ScenarioToJson(scenario->sc), 2));
        return *out_json ? WBSIM_OK : WBSIM_E_INTERNAL;
    } catch (...) {
        return WBSIM_E_INTERNAL;
    }
}

int wbsim_run(const wbsim_scenario* scenario, wbsim_result* out) {
    if (!scenario || !out) return WBSIM_E_INVALID_ARGUMENT;
    try {
        const wb::Result r = wb::io::RunScenario(SharedCore(), scenario->sc);
        wbsim_result o{};
        o.impact_velocity_m_s = scenario->sc.projectile.v;
        o.impact_energy_j = r.E0;
        o.penetration_depth_m = r.depth;
        o.residual_velocity_m_s = r.vEnd;
        o.residual_mass_kg = r.mEnd;
        o.energy_deposited_j = r.E0 - r.Eend;
        o.max_temporary_cavity_diameter_m = r.maxCavD;
        o.max_cavity_depth_m = r.sMaxCav;
        o.max_yaw_deg = wb::Deg(r.maxYaw);
        o.cumulative_deflection_deg = wb::Deg(r.theta);
        o.permanent_cavity_volume_m3 = r.crushVol;
        o.expansion_ratio = r.expanded;
        o.exited = r.exited ? 1 : 0;
        o.fragmented = r.fragmented ? 1 : 0;
        o.bone_events = static_cast<int32_t>(r.boneEvents.size());
        o.segments = static_cast<int32_t>(r.segments.size());
        *out = o;
        return WBSIM_OK;
    } catch (...) {
        return WBSIM_E_INTERNAL;
    }
}

int wbsim_run_json(const wbsim_scenario* scenario, char** out_json) {
    if (!scenario || !out_json) return WBSIM_E_INVALID_ARGUMENT;
    try {
        const wb::Result r = wb::io::RunScenario(SharedCore(), scenario->sc);
        *out_json = CopyString(wb::json::Dump(wb::io::ResultToJson(scenario->sc, r), 2));
        return *out_json ? WBSIM_OK : WBSIM_E_INTERNAL;
    } catch (...) {
        return WBSIM_E_INTERNAL;
    }
}

int wbsim_profile(const wbsim_scenario* scenario, int every, wbsim_step* out, int capacity) {
    if (!scenario || every < 1 || capacity < 0 || (capacity > 0 && !out)) return WBSIM_E_INVALID_ARGUMENT;
    try {
        wb::io::Scenario sc = scenario->sc;
        sc.options.recordEvery = every;
        const wb::Result r = wb::io::RunScenario(SharedCore(), sc);
        const int n = static_cast<int>(r.steps.size());
        for (int i = 0; i < n && i < capacity; ++i) {
            const wb::StepRecord& k = r.steps[static_cast<size_t>(i)];
            out[i] = {k.s, k.v, wb::Deg(k.psi), k.force, k.cavR, k.crushA, k.tissueId, 0};
        }
        return n;
    } catch (...) {
        return WBSIM_E_INTERNAL;
    }
}

int wbsim_monte_carlo(const wbsim_scenario* scenario, int runs, uint64_t seed, int threads, wbsim_mc_summary* out) {
    if (!scenario || !out || runs < 1 || runs > 1000000 || threads < 1) return WBSIM_E_INVALID_ARGUMENT;
    try {
        const wb::io::Scenario& sc = scenario->sc;
        const wb::mc::Summary s =
            wb::mc::RunMonteCarlo(SharedCore(), sc.projectile, wb::io::LayerSampler(sc), {0, 0, 0},
                                  wb::io::ShotDirection(sc), sc.options, runs, seed, wb::mc::Spread{}, threads);
        wbsim_mc_summary o{};
        o.runs = runs;
        o.penetration_depth_m = Stats(s.depth);
        o.energy_deposited_j = Stats(s.energyDeposited);
        o.max_temporary_cavity_diameter_m = Stats(s.maxCavD);
        o.residual_velocity_m_s = Stats(s.vEnd);
        o.max_yaw_deg = Stats(s.maxYaw, 180.0 / wb::kPi);
        o.cumulative_deflection_deg = Stats(s.theta, 180.0 / wb::kPi);
        o.exited_fraction = s.exitedFraction;
        o.fragmented_fraction = s.fragmentedFraction;
        *out = o;
        return WBSIM_OK;
    } catch (...) {
        return WBSIM_E_INTERNAL;
    }
}

void wbsim_string_free(char* s) { std::free(s); }

}  // extern "C"
