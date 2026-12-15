// wbsim-bench: dependency-free micro-benchmark of the penetration integrator.
//
//   wbsim-bench            full run (a few seconds)
//   wbsim-bench --quick    one repetition per case (smoke test for CI)
//   wbsim-bench --json     machine-readable output
//
// Each case is repeated; the median wall time is reported, with time per integration step. Timings depend on the
// machine and are not compared in tests; docs/PERFORMANCE.md records a baseline.
#include "wbsim/BallisticCore.h"
#include "wbsim/io/scenario.h"
#include "wbsim/montecarlo.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace {

struct Case {
    const char* name;
    const char* what;
    std::function<double()> run;  // returns the number of integration steps performed (also defeats dead-code removal)
};

struct Timing {
    double medianUs = 0.0, minUs = 0.0, steps = 0.0;
};

Timing Measure(const Case& c, int reps) {
    using Clock = std::chrono::steady_clock;
    std::vector<double> us;
    double steps = 0.0;
    c.run();  // warm-up
    for (int i = 0; i < reps; ++i) {
        const auto t0 = Clock::now();
        steps = c.run();
        const auto t1 = Clock::now();
        us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    std::sort(us.begin(), us.end());
    Timing t;
    t.medianUs = us[us.size() / 2];
    t.minUs = us.front();
    t.steps = steps;
    return t;
}

wb::io::Scenario HeadPhantom() {
    wb::io::Scenario sc;
    sc.projectile = wb::Fmj9();
    auto add = [&sc](const wb::TissueParams& t, double th) {
        wb::io::Layer L;
        L.tissue = t;
        L.thickness = th;
        sc.layers.push_back(L);
    };
    add(wb::Skin(3), 0.004);
    add(wb::SkullVault(1), 0.006);
    add(wb::Brain(4), 0.140);
    add(wb::SkullVault(1), 0.006);
    add(wb::Skin(3), 0.004);
    sc.hasSeed = true;
    sc.seed = 1;
    return sc;
}

}  // namespace

int main(int argc, char** argv) {
    bool quick = false, json = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--quick") == 0)
            quick = true;
        else if (std::strcmp(argv[i], "--json") == 0)
            json = true;
        else {
            std::fprintf(stderr, "usage: wbsim-bench [--quick] [--json]\n");
            return 2;
        }
    }

    const wb::Core core;
    const wb::TissueParams gel = wb::Gelatin10(), muscle = wb::Muscle();
    const wb::io::Scenario head = HeadPhantom();
    const wb::TissueSampler headSampler = wb::io::LayerSampler(head);
    const wb::Options defaults;
    const double dx = defaults.dx;

    const std::vector<Case> cases = {
        {"gelatin_9mm_fmj", "9 mm FMJ, 1 m gelatin, stops at ~51 cm",
         [&] { return core.PenetrateHomogeneous(wb::Fmj9(), gel, 1.0).depth / dx; }},
        {"muscle_556_m193", "5.56 mm M193, 30 cm muscle (yaw, fragmentation, perforation)",
         [&] { return core.PenetrateHomogeneous(wb::M193(), muscle, 0.3).depth / dx; }},
        {"gelatin_9mm_trace", "as gelatin_9mm_fmj, recording every step",
         [&] {
             wb::Options o;
             o.maxLen = 1.0;
             o.recordEvery = 1;
             const wb::Result r = core.Penetrate(
                 wb::Fmj9(), [&gel](const wb::Vec3&) { return wb::Sample{&gel, {}}; }, {0, 0, 0}, {1, 0, 0}, o);
             return static_cast<double>(r.steps.size());
         }},
        {"head_phantom_layers", "9 mm FMJ through a 5-layer head phantom (bone, re-entry sampler)",
         [&] { return wb::io::RunScenario(core, head).depth / dx; }},
        {"mc_head_100", "Monte Carlo, 100 shots through the head phantom",
         [&] {
             const wb::mc::Summary s =
                 wb::mc::RunMonteCarlo(core, head.projectile, headSampler, {0, 0, 0}, {1, 0, 0}, head.options, 100, 1);
             double n = 0.0;
             for (const wb::mc::Shot& sh : s.shots) n += sh.depth / dx;
             return n;
         }},
        {"mc_head_100_4threads", "as mc_head_100 on 4 threads (identical result)",
         [&] {
             const wb::mc::Summary s = wb::mc::RunMonteCarlo(core, head.projectile, headSampler, {0, 0, 0}, {1, 0, 0},
                                                             head.options, 100, 1, wb::mc::Spread{}, 4);
             double n = 0.0;
             for (const wb::mc::Shot& sh : s.shots) n += sh.depth / dx;
             return n;
         }},
    };

    const int reps = quick ? 1 : 25;
    if (json)
        std::printf("{\n  \"repetitions\": %d,\n  \"cases\": [\n", reps);
    else
        std::printf("%-22s %12s %12s %10s %12s\n", "case", "median_us", "min_us", "steps", "ns_per_step");
    for (size_t i = 0; i < cases.size(); ++i) {
        const Timing t = Measure(cases[i], reps);
        const double nsPerStep = t.steps > 0 ? 1000.0 * t.medianUs / t.steps : 0.0;
        if (json)
            std::printf("    {\"name\": \"%s\", \"median_us\": %.1f, \"min_us\": %.1f, \"steps\": %.0f, "
                        "\"ns_per_step\": %.1f}%s\n",
                        cases[i].name, t.medianUs, t.minUs, t.steps, nsPerStep, i + 1 < cases.size() ? "," : "");
        else
            std::printf("%-22s %12.1f %12.1f %10.0f %12.1f   %s\n", cases[i].name, t.medianUs, t.minUs, t.steps,
                        nsPerStep, cases[i].what);
    }
    if (json) std::printf("  ]\n}\n");
    return 0;
}
