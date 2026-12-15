// SPDX-License-Identifier: MIT
// wbsim/io/scenario.h — Scenario files: one shot into a layered target, described in JSON.
// Part of wbsim-core. Units: SI. Format reference: docs/SCENARIOS.md, schema/scenario.schema.json.
//
//   wb::io::Scenario sc; std::vector<wb::Issue> issues;
//   if (!wb::io::LoadScenario(text, sc, issues)) { for (auto& i : issues) puts(wb::Format(i).c_str()); }
//   const wb::Result r = wb::io::RunScenario(core, sc);
//   std::string out = wb::json::Dump(wb::io::ResultToJson(sc, r), 2);
//
// Unknown keys are errors (a typo must not silently fall back to a default). Every error names the JSON path of
// the offending field, e.g. "target.layers[2].thickness".
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "../input_check.h"
#include "../penetration.h"
#include "../presets.h"
#include "../tissue.h"
#include "json.h"

namespace wb {
namespace io {

constexpr int kScenarioVersion = 1;

// ---------------------------------------------------------------- preset registry
struct ProjectilePreset {
    const char* name;
    const char* description;
    ProjectileParams (*make)();
};
inline const std::vector<ProjectilePreset>& ProjectilePresets() {
    static const std::vector<ProjectilePreset> v = {
        {"9mm-fmj", "9x19 mm 124 gr full metal jacket, 360 m/s", [] { return Fmj9(); }},
        {"9mm-jhp", "9x19 mm jacketed hollow point (expanding), 350 m/s", [] { return Jhp9(); }},
        {"38-lrn", ".38 Special 158 gr lead round nose, 304.5 m/s", [] { return Lrn38(); }},
        {"45-fmj", ".45 ACP 230 gr full metal jacket, 255 m/s", [] { return Fmj45(); }},
        {"357sig-fn", ".357 SIG 125 gr flat nose, 410 m/s", [] { return Sig357Fn(); }},
        {"556-m193", "5.56x45 mm M193 55 gr (yaws and fragments), 960 m/s", [] { return M193(); }},
        {"762x39-fmj", "7.62x39 mm 123 gr full metal jacket, 715 m/s", [] { return Fmj762x39(); }},
        {"steel-bb", "4.5 mm steel sphere, 150 m/s", [] { return SteelBB(150.0); }},
    };
    return v;
}
inline const ProjectilePreset* FindProjectilePreset(const std::string& name) {
    for (const ProjectilePreset& p : ProjectilePresets())
        if (name == p.name) return &p;
    return nullptr;
}

struct TissuePreset {
    const char* name;
    TissueParams (*make)();
};
inline const std::vector<TissuePreset>& TissuePresets() {
    static const std::vector<TissuePreset> v = {
        {"gelatin", [] { return Gelatin10(); }},
        {"skin", [] { return Skin(); }},
        {"skull_vault", [] { return SkullVault(); }},
        {"thin_bone", [] { return ThinBone(); }},
        {"cancellous_bone", [] { return CancellousBone(); }},
        {"cartilage", [] { return Cartilage(); }},
        {"muscle", [] { return Muscle(); }},
        {"fat", [] { return Fat(); }},
        {"brain", [] { return Brain(); }},
        {"liver", [] { return Liver(); }},
        {"spleen", [] { return Spleen(); }},
        {"kidney", [] { return Kidney(); }},
        {"heart", [] { return Heart(); }},
        {"lung", [] { return Lung(); }},
        {"hollow_viscus", [] { return HollowViscus(); }},
        {"fluid_filled_organ", [] { return FluidOrgan(); }},
        {"solid_organ", [] { return SolidOrgan(); }},
        {"airway", [] { return Airway(); }},
        {"artery", [] { return Artery(); }},
        {"vein", [] { return Vein(); }},
        {"femoral_artery", [] { return FemoralArtery(); }},
        {"aorta", [] { return Aorta(); }},
        {"vena_cava", [] { return VenaCava(); }},
        {"carotid_artery", [] { return CarotidArtery(); }},
    };
    return v;
}
inline const TissuePreset* FindTissuePreset(const std::string& name) {
    for (const TissuePreset& t : TissuePresets())
        if (name == t.name) return &t;
    return nullptr;
}

inline const char* NoseName(ENose n) {
    switch (n) {
    case ENose::Sphere:
        return "sphere";
    case ENose::Round:
        return "round";
    case ENose::Flat:
        return "flat";
    case ENose::HollowPoint:
        return "hollow_point";
    case ENose::Spitzer:
        return "spitzer";
    }
    return "round";
}

// ---------------------------------------------------------------- scenario
struct Layer {
    bool air = false;        // gap of air: no tissue (the projectile flies straight, see Options::maxAirGap)
    TissueParams tissue;     // id is set to the layer index by the loader
    double thickness = 0.0;  // m, along +x
    double confineR = 0.0;   // m, largest temporary-cavity radius in this layer (0 = unconfined)
    std::string presetName;  // preset the tissue started from ("" = defaults)
};

struct Scenario {
    std::string description;
    std::string projectilePreset;  // "" = started from ProjectileParams defaults
    ProjectileParams projectile;
    std::vector<Layer> layers;
    double obliquityDeg = 0.0;  // angle between the shot and +x, in the x-y plane
    Options options;            // options.rng is set by RunScenario when hasSeed
    bool hasSeed = false;
    uint64_t seed = 0;
    std::shared_ptr<std::deque<std::string>> names = std::make_shared<std::deque<std::string>>();  // custom names
};

namespace detail {
struct Ctx {
    std::vector<Issue>& out;
    void Err(const std::string& path, const std::string& msg) {
        out.push_back({Severity::Error, path, msg, std::nan("")});
    }
    bool Known(const json::Value& obj, const std::string& path, std::initializer_list<const char*> keys) {
        bool ok = true;
        for (size_t i = 0; i < obj.size(); ++i) {
            const std::string& key = obj.KeyAt(i);
            bool found = false;
            for (const char* k : keys) found = found || key == k;
            if (!found) {
                std::string list;
                for (const char* k : keys) list += std::string(list.empty() ? "" : ", ") + k;
                Err(path + key, "unknown key (allowed: " + list + ")");
                ok = false;
            }
        }
        return ok;
    }
    // Reads a number if the key is present; reports a type error otherwise.
    void Num(const json::Value& obj, const char* key, const std::string& path, double& dst) {
        const json::Value* v = obj.Find(key);
        if (!v) return;
        if (!v->IsNumber()) {
            Err(path + key, "must be a number");
            return;
        }
        dst = v->AsNumber();
    }
    void Bool(const json::Value& obj, const char* key, const std::string& path, bool& dst) {
        const json::Value* v = obj.Find(key);
        if (!v) return;
        if (!v->IsBool()) {
            Err(path + key, "must be true or false");
            return;
        }
        dst = v->AsBool();
    }
    void Int(const json::Value& obj, const char* key, const std::string& path, int& dst) {
        const json::Value* v = obj.Find(key);
        if (!v) return;
        const double d = v->AsNumber(0.5);
        if (!v->IsNumber() || d != std::floor(d) || std::fabs(d) > 2e9) {
            Err(path + key, "must be an integer");
            return;
        }
        dst = static_cast<int>(d);
    }
};

inline bool ReadProjectile(Ctx& c, const json::Value& j, Scenario& sc) {
    const std::string P = "projectile.";
    if (!j.IsObject()) {
        c.Err("projectile", "must be an object");
        return false;
    }
    c.Known(j, P,
            {"preset", "diameter", "mass", "length", "velocity", "nose", "yaw_length", "entry_yaw_deg", "expansion",
             "fragmentation"});
    ProjectileParams p;
    if (const json::Value* pr = j.Find("preset")) {
        const ProjectilePreset* preset = pr->IsString() ? FindProjectilePreset(pr->AsString()) : nullptr;
        if (!preset) {
            std::string list;
            for (const ProjectilePreset& x : ProjectilePresets())
                list += std::string(list.empty() ? "" : ", ") + x.name;
            c.Err(P + "preset", "unknown projectile preset (known: " + list + ")");
            return false;
        }
        p = preset->make();
        sc.projectilePreset = preset->name;
    }
    c.Num(j, "diameter", P, p.d);
    c.Num(j, "mass", P, p.m);
    c.Num(j, "length", P, p.L);
    c.Num(j, "velocity", P, p.v);
    if (const json::Value* n = j.Find("nose")) {
        bool ok = false;
        for (ENose e : {ENose::Sphere, ENose::Round, ENose::Flat, ENose::HollowPoint, ENose::Spitzer})
            if (n->IsString() && n->AsString() == NoseName(e)) p.nose = e, ok = true;
        if (!ok) c.Err(P + "nose", "must be one of sphere, round, flat, hollow_point, spitzer");
    }
    if (const json::Value* y = j.Find("yaw_length")) {
        if (y->IsNull())
            p.yawLen = kNoYaw;
        else if (y->IsNumber())
            p.yawLen = y->AsNumber();
        else
            c.Err(P + "yaw_length", "must be a number (m) or null (never yaws)");
    }
    if (j.Has("entry_yaw_deg")) {
        double deg = Deg(p.psi0);
        c.Num(j, "entry_yaw_deg", P, deg);
        p.psi0 = Rad(deg);
    }
    if (const json::Value* e = j.Find("expansion")) {
        if (e->IsNull()) {
            p.hasExp = false;
        } else if (!e->IsObject()) {
            c.Err(P + "expansion", "must be an object or null");
        } else {
            const std::string E = P + "expansion.";
            c.Known(*e, E, {"ratio", "min_velocity", "length"});
            p.hasExp = true;
            c.Num(*e, "ratio", E, p.exp.ratio);
            c.Num(*e, "min_velocity", E, p.exp.vMin);
            c.Num(*e, "length", E, p.exp.len);
        }
    }
    if (const json::Value* f = j.Find("fragmentation")) {
        if (f->IsNull()) {
            p.frag.enabled = false;
        } else if (!f->IsObject()) {
            c.Err(P + "fragmentation", "must be an object or null");
        } else {
            const std::string F = P + "fragmentation.";
            c.Known(*f, F, {"v50", "width", "mass_loss", "drag_multiplier"});
            p.frag.enabled = true;
            c.Num(*f, "v50", F, p.frag.v50);
            c.Num(*f, "width", F, p.frag.width);
            c.Num(*f, "mass_loss", F, p.frag.massLoss);
            c.Num(*f, "drag_multiplier", F, p.frag.cdMul);
        }
    }
    sc.projectile = p;
    return true;
}

inline void ReadTissue(Ctx& c, const json::Value& j, const std::string& P, Layer& L, Scenario& sc) {
    if (j.IsString()) {
        const TissuePreset* t = FindTissuePreset(j.AsString());
        if (!t) {
            std::string list;
            for (const TissuePreset& x : TissuePresets()) list += std::string(list.empty() ? "" : ", ") + x.name;
            c.Err(P.substr(0, P.size() - 1), "unknown tissue preset '" + j.AsString() + "' (known: " + list + ")");
            return;
        }
        L.tissue = t->make();
        L.presetName = t->name;
        return;
    }
    if (!j.IsObject()) {
        c.Err(P.substr(0, P.size() - 1), "must be a preset name or an object");
        return;
    }
    c.Known(j, P,
            {"preset", "name", "density", "strength", "entry_energy_density", "bone", "bevels", "elastic",
             "fail_strain", "cavity_tolerance_radius", "organ_mass", "blood_flow", "lumen_diameter"});
    if (const json::Value* pr = j.Find("preset")) {
        const TissuePreset* t = pr->IsString() ? FindTissuePreset(pr->AsString()) : nullptr;
        if (!t) {
            c.Err(P + "preset", "unknown tissue preset");
            return;
        }
        L.tissue = t->make();
        L.presetName = t->name;
    }
    if (const json::Value* n = j.Find("name")) {
        if (!n->IsString() || n->AsString().empty()) {
            c.Err(P + "name", "must be a non-empty string");
        } else {
            sc.names->push_back(n->AsString());
            L.tissue.name = sc.names->back().c_str();
        }
    }
    TissueParams& t = L.tissue;
    c.Num(j, "density", P, t.rho);
    c.Num(j, "strength", P, t.sigma);
    c.Num(j, "entry_energy_density", P, t.entryEnergyDensity);
    c.Bool(j, "bone", P, t.bone);
    c.Bool(j, "bevels", P, t.bevels);
    c.Bool(j, "elastic", P, t.elastic);
    c.Num(j, "fail_strain", P, t.failStrain);
    c.Num(j, "cavity_tolerance_radius", P, t.cavTolRadius);
    c.Num(j, "organ_mass", P, t.organMass);
    c.Num(j, "blood_flow", P, t.bloodFlow);
    c.Num(j, "lumen_diameter", P, t.lumenDiameter);
}

inline uint64_t SplitMix(uint64_t& s) {
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
}  // namespace detail

/** Parses and validates a scenario. Returns false if there is any error (then `out` is unchanged); `issues` also
 *  receives warnings. */
inline bool LoadScenario(const std::string& text, Scenario& out, std::vector<Issue>& issues) {
    Scenario sc;  // filled here, moved into `out` only on success
    json::Value root;
    json::Error perr;
    if (!json::Parse(text, root, perr)) {
        issues.push_back(
            {Severity::Error, "json",
             "line " + std::to_string(perr.line) + ", column " + std::to_string(perr.column) + ": " + perr.message,
             std::nan("")});
        return false;
    }
    detail::Ctx c{issues};
    const size_t before = issues.size();
    if (!root.IsObject()) {
        c.Err("(root)", "a scenario must be a JSON object");
        return false;
    }
    c.Known(root, "", {"wbsim_scenario", "description", "projectile", "target", "shot", "options"});
    const json::Value* ver = root.Find("wbsim_scenario");
    if (!ver || !ver->IsNumber() || ver->AsNumber() != kScenarioVersion)
        c.Err("wbsim_scenario", "must be present and equal to 1 (the format version)");
    if (const json::Value* d = root.Find("description")) {
        if (d->IsString())
            sc.description = d->AsString();
        else
            c.Err("description", "must be a string");
    }
    if (const json::Value* p = root.Find("projectile"))
        detail::ReadProjectile(c, *p, sc);
    else
        c.Err("projectile", "is required");

    const json::Value* target = root.Find("target");
    const json::Value* layers = target ? target->Find("layers") : nullptr;
    if (!target || !target->IsObject()) {
        c.Err("target", "is required and must be an object with \"layers\"");
    } else {
        c.Known(*target, "target.", {"layers"});
        if (!layers || !layers->IsArray() || layers->size() == 0) {
            c.Err("target.layers", "must be a non-empty array");
        } else {
            for (size_t i = 0; i < layers->size(); ++i) {
                const json::Value& lj = (*layers)[i];
                const std::string P = "target.layers[" + std::to_string(i) + "].";
                Layer L;
                if (!lj.IsObject()) {
                    c.Err(P.substr(0, P.size() - 1), "must be an object");
                    continue;
                }
                c.Known(lj, P, {"tissue", "thickness", "air", "confine_radius"});
                if (const json::Value* a = lj.Find("air")) {
                    if (!a->IsNumber()) {
                        c.Err(P + "air", "must be a thickness in m");
                    } else {
                        L.air = true;
                        L.thickness = a->AsNumber();
                    }
                    if (lj.Has("tissue") || lj.Has("thickness"))
                        c.Err(P + "air", "an air layer has no tissue or thickness");
                } else {
                    if (const json::Value* t = lj.Find("tissue"))
                        detail::ReadTissue(c, *t, P + "tissue.", L, sc);
                    else
                        c.Err(P + "tissue", "is required (or use \"air\": thickness)");
                    if (!lj.Has("thickness")) c.Err(P + "thickness", "is required (m)");
                    c.Num(lj, "thickness", P, L.thickness);
                    c.Num(lj, "confine_radius", P, L.confineR);
                }
                if (!(std::isfinite(L.thickness) && L.thickness > 0.0))
                    c.Err(P + (L.air ? "air" : "thickness"), "must be finite and > 0 m");
                if (L.confineR < 0.0 || !std::isfinite(L.confineR))
                    c.Err(P + "confine_radius", "must be finite and >= 0 m");
                L.tissue.id = static_cast<int>(i);
                if (!L.air) Append(issues, CheckTissue(L.tissue, P + "tissue."));
                sc.layers.push_back(L);
            }
        }
    }
    if (const json::Value* s = root.Find("shot")) {
        if (!s->IsObject()) {
            c.Err("shot", "must be an object");
        } else {
            c.Known(*s, "shot.", {"obliquity_deg"});
            c.Num(*s, "obliquity_deg", "shot.", sc.obliquityDeg);
            if (!(sc.obliquityDeg > -90.0 && sc.obliquityDeg < 90.0))
                c.Err("shot.obliquity_deg", "must be in (-90, 90) degrees");
        }
    }
    Options& o = sc.options;
    o.maxTissueId = static_cast<int>(std::max<size_t>(sc.layers.size(), 1));
    if (const json::Value* oj = root.Find("options")) {
        if (!oj->IsObject()) {
            c.Err("options", "must be an object");
        } else {
            const std::string P = "options.";
            c.Known(
                *oj, P,
                {"step", "max_length", "record_every", "yaw_azimuth_deg", "max_air_gap", "seed", "fragmentation_roll"});
            c.Num(*oj, "step", P, o.dx);
            c.Num(*oj, "max_length", P, o.maxLen);
            c.Int(*oj, "record_every", P, o.recordEvery);
            double az = Deg(o.yawAzimuth);
            c.Num(*oj, "yaw_azimuth_deg", P, az);
            o.yawAzimuth = Rad(az);
            c.Num(*oj, "max_air_gap", P, o.maxAirGap);
            c.Num(*oj, "fragmentation_roll", P, o.fragRoll);
            if (const json::Value* sd = oj->Find("seed")) {
                const double d = sd->AsNumber(-1);
                if (!sd->IsNumber() || d < 0 || d != std::floor(d) || d > 9007199254740992.0) {
                    c.Err(P + "seed", "must be a non-negative integer (at most 2^53)");
                } else {
                    sc.hasSeed = true;
                    sc.seed = static_cast<uint64_t>(d);
                }
            }
        }
    }
    // An air layer between tissue layers needs a re-entry search at least as long as the gap.
    double gap = 0.0;
    for (const Layer& L : sc.layers)
        if (L.air) gap = std::max(gap, L.thickness);
    if (gap > 0.0 && o.maxAirGap < gap) o.maxAirGap = gap + 1e-3;
    Append(issues, CheckProjectile(sc.projectile));
    Append(issues, CheckOptions(o));
    for (size_t k = before; k < issues.size(); ++k)
        if (issues[k].severity == Severity::Error) return false;
    out = std::move(sc);
    return true;
}

/** Tissue sampler for the layer stack: layers follow each other along +x from x = 0. Entering faces have the
 *  outward normal −x. The returned sampler refers to `sc`, which must outlive it. */
inline TissueSampler LayerSampler(const Scenario& sc) {
    return [&sc](const Vec3& p) -> Sample {
        if (p.x < 0.0) return {};
        double x0 = 0.0;
        for (const Layer& L : sc.layers) {
            if (p.x < x0 + L.thickness) {
                if (L.air) return {};
                return {&L.tissue, {-1, 0, 0}, L.confineR};
            }
            x0 += L.thickness;
        }
        return {};
    };
}

/** Shot direction: obliquity in the x-y plane. */
inline Vec3 ShotDirection(const Scenario& sc) {
    return {std::cos(Rad(sc.obliquityDeg)), std::sin(Rad(sc.obliquityDeg)), 0.0};
}

/** Runs the scenario (deterministic for a given seed). */
inline Result RunScenario(const Core& core, const Scenario& sc) {
    Options o = sc.options;
    std::shared_ptr<uint64_t> state;
    if (sc.hasSeed) {
        state = std::make_shared<uint64_t>(sc.seed);
        o.rng = [state]() { return static_cast<double>(detail::SplitMix(*state) >> 11) * (1.0 / 9007199254740992.0); };
    }
    return core.Penetrate(sc.projectile, LayerSampler(sc), {0, 0, 0}, ShotDirection(sc), o);
}

/** Writes the scenario with every parameter explicit (presets expanded). Loading the output gives the same
 *  parameters (round trip). */
inline json::Value ScenarioToJson(const Scenario& sc) {
    using json::Value;
    Value root = Value::Object();
    root.Set("wbsim_scenario", kScenarioVersion);
    if (!sc.description.empty()) root.Set("description", sc.description);
    const ProjectileParams& p = sc.projectile;
    Value pj = Value::Object();
    pj.Set("diameter", p.d);
    pj.Set("mass", p.m);
    pj.Set("length", p.L);
    pj.Set("velocity", p.v);
    pj.Set("nose", NoseName(p.nose));
    pj.Set("yaw_length", std::isfinite(p.yawLen) ? Value(p.yawLen) : Value());
    pj.Set("entry_yaw_deg", Deg(p.psi0));
    if (p.hasExp) {
        Value e = Value::Object();
        e.Set("ratio", p.exp.ratio);
        e.Set("min_velocity", p.exp.vMin);
        e.Set("length", p.exp.len);
        pj.Set("expansion", e);
    } else {
        pj.Set("expansion", Value());
    }
    if (p.frag.enabled) {
        Value f = Value::Object();
        f.Set("v50", p.frag.v50);
        f.Set("width", p.frag.width);
        f.Set("mass_loss", p.frag.massLoss);
        f.Set("drag_multiplier", p.frag.cdMul);
        pj.Set("fragmentation", f);
    } else {
        pj.Set("fragmentation", Value());
    }
    root.Set("projectile", pj);
    Value layers = Value::Array();
    for (const Layer& L : sc.layers) {
        Value lj = Value::Object();
        if (L.air) {
            lj.Set("air", L.thickness);
        } else {
            const TissueParams& t = L.tissue;
            Value tj = Value::Object();
            tj.Set("name", t.name);
            tj.Set("density", t.rho);
            tj.Set("strength", t.sigma);
            tj.Set("entry_energy_density", t.entryEnergyDensity);
            tj.Set("bone", t.bone);
            tj.Set("bevels", t.bevels);
            tj.Set("elastic", t.elastic);
            tj.Set("fail_strain", t.failStrain);
            tj.Set("cavity_tolerance_radius", t.cavTolRadius);
            tj.Set("organ_mass", t.organMass);
            tj.Set("blood_flow", t.bloodFlow);
            tj.Set("lumen_diameter", t.lumenDiameter);
            lj.Set("tissue", tj);
            lj.Set("thickness", L.thickness);
            if (L.confineR > 0.0) lj.Set("confine_radius", L.confineR);
        }
        layers.Push(lj);
    }
    Value target = Value::Object();
    target.Set("layers", layers);
    root.Set("target", target);
    Value shot = Value::Object();
    shot.Set("obliquity_deg", sc.obliquityDeg);
    root.Set("shot", shot);
    const Options& o = sc.options;
    Value oj = Value::Object();
    oj.Set("step", o.dx);
    oj.Set("max_length", o.maxLen);
    oj.Set("record_every", o.recordEvery);
    oj.Set("yaw_azimuth_deg", Deg(o.yawAzimuth));
    oj.Set("max_air_gap", o.maxAirGap);
    oj.Set("fragmentation_roll", o.fragRoll);
    if (sc.hasSeed) oj.Set("seed", static_cast<double>(sc.seed));
    root.Set("options", oj);
    return root;
}

/** Result as JSON: summary, per-layer energy and path, bone events, segments, and the step trace if recorded. */
inline json::Value ResultToJson(const Scenario& sc, const Result& r) {
    using json::Value;
    Value out = Value::Object();
    out.Set("projectile", sc.projectilePreset.empty() ? Value("custom") : Value(sc.projectilePreset));
    out.Set("impact_velocity_m_s", sc.projectile.v);
    out.Set("impact_energy_j", r.E0);
    out.Set("exited", r.exited);
    out.Set("penetration_depth_m", r.depth);
    out.Set("residual_velocity_m_s", r.vEnd);
    out.Set("residual_mass_kg", r.mEnd);
    out.Set("energy_deposited_j", r.E0 - r.Eend);
    out.Set("max_temporary_cavity_diameter_m", r.maxCavD);
    out.Set("max_cavity_depth_m", r.sMaxCav);
    out.Set("max_yaw_deg", Deg(r.maxYaw));
    out.Set("cumulative_deflection_deg", Deg(r.theta));
    out.Set("permanent_cavity_volume_m3", r.crushVol);
    out.Set("fragmented", r.fragmented);
    out.Set("expansion_ratio", r.expanded);
    Value layers = Value::Array();
    for (size_t i = 0; i < sc.layers.size(); ++i) {
        const Layer& L = sc.layers[i];
        Value lj = Value::Object();
        lj.Set("index", static_cast<int>(i));
        lj.Set("tissue", L.air ? "air" : L.tissue.name);
        lj.Set("thickness_m", L.thickness);
        const bool has = !L.air && i < r.pathByTissue.size();
        lj.Set("path_m", has ? r.pathByTissue[i] : 0.0);
        lj.Set("energy_j", has ? r.energyByTissue[i] : 0.0);
        lj.Set("peak_force_n", has ? r.maxForceByTissue[i] : 0.0);
        lj.Set("permanent_cavity_m3", has ? r.crushVolByTissue[i] : 0.0);
        layers.Push(lj);
    }
    out.Set("layers", layers);
    Value bones = Value::Array();
    for (const BoneEvent& e : r.boneEvents) {
        Value b = Value::Object();
        b.Set("kind", e.kind == EBoneEvent::Perforation ? "perforation"
                      : e.kind == EBoneEvent::Embedded  ? "embedded"
                                                        : "ricochet");
        b.Set("layer", e.tissueId);
        b.Set("incidence_deg", Deg(e.incidence));
        b.Set("velocity_before_m_s", e.vBefore);
        b.Set("velocity_after_m_s", e.vAfter);
        b.Set("arrival_defect_diameter_m", e.arrivalD);
        b.Set("departure_defect_diameter_m", e.departureD);
        b.Set("beveled", e.beveled);
        b.Set("removed_mass_kg", e.removedMass);
        bones.Push(b);
    }
    out.Set("bone_events", bones);
    Value segs = Value::Array();
    for (const Segment& s : r.segments) {
        Value g = Value::Object();
        g.Set("path_in_m", s.sIn);
        g.Set("path_out_m", s.sOut);
        g.Set("velocity_in_m_s", s.vIn);
        g.Set("velocity_out_m_s", s.vOut);
        g.Set("exited", s.exited);
        segs.Push(g);
    }
    out.Set("segments", segs);
    if (!r.steps.empty()) {
        Value s = Value::Array(), v = Value::Array(), psi = Value::Array(), f = Value::Array(), cav = Value::Array(),
              layer = Value::Array();
        for (const StepRecord& k : r.steps) {
            s.Push(k.s);
            v.Push(k.v);
            psi.Push(Deg(k.psi));
            f.Push(k.force);
            cav.Push(k.cavR);
            layer.Push(k.tissueId);
        }
        Value t = Value::Object();
        t.Set("path_m", s);
        t.Set("velocity_m_s", v);
        t.Set("yaw_deg", psi);
        t.Set("force_n", f);
        t.Set("cavity_radius_m", cav);
        t.Set("layer", layer);
        out.Set("trace", t);
    }
    return out;
}

}  // namespace io
}  // namespace wb
