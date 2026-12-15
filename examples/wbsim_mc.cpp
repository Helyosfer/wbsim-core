// SPDX-License-Identifier: MIT
// wbsim-mc — shot-to-shot scatter and model-constant sensitivity for a scenario file.
//
//   wbsim-mc --scenario examples/scenarios/gelatin_block.json --runs 500 --seed 1
//   wbsim-mc --scenario examples/scenarios/gelatin_block.json --sensitivity --step 0.1
//
// Prints JSON. Scatter: entry yaw drawn from 1-3 deg, random yaw-plane azimuth, fragmentation and bone draws
// (docs/UNCERTAINTY.md). Sensitivity: elasticity of each output with respect to each penetration constant.
#include "wbsim/io/scenario.h"
#include "wbsim/montecarlo.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace {

void Usage() {
    std::printf("usage: wbsim-mc --scenario FILE.json [--runs N] [--seed S] [--threads T] [--shots]\n");
    std::printf("       wbsim-mc --scenario FILE.json --sensitivity [--step FRACTION]\n\n");
    std::printf("Monte Carlo scatter (default 300 runs, seed 1) or one-at-a-time sensitivity (default step 0.1)\n");
    std::printf("of a scenario (docs/SCENARIOS.md). Output is JSON; see docs/UNCERTAINTY.md.\n");
    std::printf("--threads runs shots in parallel; the output is identical for every thread count.\n");
}

wb::json::Value StatsJson(const wb::mc::Stats& s, double scale = 1.0) {
    wb::json::Value v = wb::json::Value::Object();
    v.Set("mean", s.mean * scale);
    v.Set("sd", s.sd * scale);
    v.Set("min", s.min * scale);
    v.Set("p05", s.p05 * scale);
    v.Set("p25", s.p25 * scale);
    v.Set("p50", s.p50 * scale);
    v.Set("p75", s.p75 * scale);
    v.Set("p95", s.p95 * scale);
    v.Set("max", s.max * scale);
    return v;
}

}  // namespace

int main(int argc, char** argv) {
    std::string file;
    int runs = 300, threads = 1;
    double seed = 1, step = 0.1;
    bool sensitivity = false, shots = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "error: missing value for %s\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        auto number = [&](const char* text) {
            char* end = nullptr;
            const double v = std::strtod(text, &end);
            if (end == text || *end != '\0') {
                std::fprintf(stderr, "error: %s: not a number: '%s'\n", a.c_str(), text);
                std::exit(2);
            }
            return v;
        };
        if (a == "--scenario")
            file = next();
        else if (a == "--runs") {
            const double r = number(next());
            if (r < 1 || r > 1e6 || r != static_cast<double>(static_cast<int>(r))) {
                std::fprintf(stderr, "error: --runs must be an integer in [1, 1000000]\n");
                return 2;
            }
            runs = static_cast<int>(r);
        } else if (a == "--seed") {
            seed = number(next());
            if (seed < 0 || seed != static_cast<double>(static_cast<uint64_t>(seed))) {
                std::fprintf(stderr, "error: --seed must be a non-negative integer\n");
                return 2;
            }
        } else if (a == "--threads") {
            const double t = number(next());
            if (t < 1 || t > 256 || t != static_cast<double>(static_cast<int>(t))) {
                std::fprintf(stderr, "error: --threads must be an integer in [1, 256]\n");
                return 2;
            }
            threads = static_cast<int>(t);
        } else if (a == "--step") {
            step = number(next());
            if (!(step > 0.0 && step < 0.5)) {
                std::fprintf(stderr, "error: --step must be in (0, 0.5)\n");
                return 2;
            }
        } else if (a == "--sensitivity")
            sensitivity = true;
        else if (a == "--shots")
            shots = true;
        else if (a == "--help" || a == "-h") {
            Usage();
            return 0;
        } else {
            std::fprintf(stderr, "error: unknown argument: %s\n\n", a.c_str());
            Usage();
            return 2;
        }
    }
    if (file.empty()) {
        Usage();
        return 2;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "error: cannot open scenario file '%s'\n", file.c_str());
        return 2;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    wb::io::Scenario sc;
    std::vector<wb::Issue> issues;
    const bool ok = wb::io::LoadScenario(buf.str(), sc, issues);
    for (const wb::Issue& i : issues) std::fprintf(stderr, "%s: %s\n", file.c_str(), wb::Format(i).c_str());
    if (!ok) return 2;

    const wb::Core core;
    const wb::TissueSampler sampler = wb::io::LayerSampler(sc);
    const wb::Vec3 dir = wb::io::ShotDirection(sc);
    wb::json::Value out = wb::json::Value::Object();
    out.Set("scenario", file);
    out.Set("projectile", sc.projectilePreset.empty() ? "custom" : sc.projectilePreset);

    if (sensitivity) {
        const auto rows = wb::mc::Sensitivity(core, sc.projectile, sampler, {0, 0, 0}, dir, sc.options, step);
        out.Set("method", "one-at-a-time, central difference");
        out.Set("step", step);
        wb::json::Value names = wb::json::Value::Array();
        for (const auto& o : wb::mc::DefaultOutputs()) names.Push(o.name);
        out.Set("outputs", names);
        wb::json::Value arr = wb::json::Value::Array();
        for (const auto& r : rows) {
            wb::json::Value v = wb::json::Value::Object();
            v.Set("constant", r.factor);
            v.Set("label", r.label);
            v.Set("value", r.base);
            wb::json::Value el = wb::json::Value::Object();
            for (size_t k = 0; k < r.elasticity.size(); ++k) el.Set(wb::mc::DefaultOutputs()[k].name, r.elasticity[k]);
            v.Set("elasticity", el);
            arr.Push(v);
        }
        out.Set("sensitivity", arr);
    } else {
        const wb::mc::Summary s = wb::mc::RunMonteCarlo(core, sc.projectile, sampler, {0, 0, 0}, dir, sc.options, runs,
                                                        static_cast<uint64_t>(seed), wb::mc::Spread{}, threads);
        out.Set("runs", runs);
        out.Set("seed", seed);
        out.Set("entry_yaw_deg_range", "1-3 (Fackler 1987)");
        out.Set("penetration_depth_m", StatsJson(s.depth));
        out.Set("energy_deposited_j", StatsJson(s.energyDeposited));
        out.Set("max_temporary_cavity_diameter_m", StatsJson(s.maxCavD));
        out.Set("residual_velocity_m_s", StatsJson(s.vEnd));
        out.Set("max_yaw_deg", StatsJson(s.maxYaw, 180.0 / wb::kPi));
        out.Set("cumulative_deflection_deg", StatsJson(s.theta, 180.0 / wb::kPi));
        out.Set("exited_fraction", s.exitedFraction);
        out.Set("fragmented_fraction", s.fragmentedFraction);
        if (shots) {
            wb::json::Value arr = wb::json::Value::Array();
            for (const auto& x : s.shots) {
                wb::json::Value v = wb::json::Value::Object();
                v.Set("entry_yaw_deg", wb::Deg(x.psi0));
                v.Set("depth_m", x.depth);
                v.Set("energy_deposited_j", x.energyDeposited);
                v.Set("residual_velocity_m_s", x.vEnd);
                v.Set("exited", x.exited);
                arr.Push(v);
            }
            out.Set("shots", arr);
        }
    }
    std::printf("%s\n", wb::json::Dump(out, 2).c_str());
    return 0;
}
