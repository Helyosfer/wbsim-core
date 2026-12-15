// SPDX-License-Identifier: MIT
// Monte Carlo scatter and sensitivity (wbsim/montecarlo.h).
#include <wbsim/BallisticCore.h>
#include <wbsim/montecarlo.h>

#include "harness.h"

using namespace wb;

namespace {
const TissueParams& Gel() {
    static const TissueParams g = Gelatin10();
    return g;
}
const TissueSampler kGel = [](const Vec3& p) { return p.x < 0 ? Sample{} : Sample{&Gel(), {-1, 0, 0}}; };
}  // namespace

WB_TEST(montecarlo, percentiles_of_known_data) {
    std::vector<double> x;
    for (int i = 1; i <= 101; ++i) x.push_back(i);
    const mc::Stats s = mc::Describe(x);
    WB_CHECK_NEAR(s.mean, 51.0, 1e-12);
    WB_CHECK_NEAR(s.p50, 51.0, 1e-12);
    WB_CHECK_NEAR(s.p05, 6.0, 1e-12);
    WB_CHECK_NEAR(s.p95, 96.0, 1e-12);
    WB_CHECK_NEAR(s.min, 1.0, 0.0);
    WB_CHECK_NEAR(s.max, 101.0, 0.0);
    WB_CHECK_NEAR(s.sd, std::sqrt(101.0 * 102.0 / 12.0), 1e-9);  // sample sd of 1..n = sqrt(n(n+1)/12)
    WB_CHECK_NEAR(mc::Percentile({1.0, 3.0}, 0.25), 1.5, 1e-15);
    WB_CHECK(std::isnan(mc::Percentile({}, 0.5)));
}

WB_TEST(montecarlo, same_seed_same_result_and_order_independence) {
    const Core core;
    const mc::Summary a = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 40, 7);
    const mc::Summary b = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 40, 7);
    const mc::Summary c = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 20, 7);
    const mc::Summary d = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 40, 8);
    WB_CHECK(a.shots.size() == 40 && c.shots.size() == 20);
    bool same = true, prefix = true, differs = false;
    for (size_t i = 0; i < a.shots.size(); ++i) {
        same = same && a.shots[i].depth == b.shots[i].depth && a.shots[i].psi0 == b.shots[i].psi0;
        if (i < c.shots.size())
            prefix = prefix && a.shots[i].psi0 == c.shots[i].psi0 && a.shots[i].depth == c.shots[i].depth;
        differs = differs || a.shots[i].psi0 != d.shots[i].psi0;
    }
    WB_CHECK(same);
    WB_CHECK(prefix);  // shot i depends only on (seed, i)
    WB_CHECK(differs);
}

WB_TEST(montecarlo, draws_respect_the_spread) {
    const Core core;
    mc::Spread sp;
    sp.psi0MinDeg = 1.5;
    sp.psi0MaxDeg = 2.5;
    const mc::Summary s = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 200, 3, sp);
    double lo = 1e9, hi = -1e9, azLo = 1e9, azHi = -1e9;
    for (const mc::Shot& x : s.shots) {
        lo = std::fmin(lo, Deg(x.psi0));
        hi = std::fmax(hi, Deg(x.psi0));
        azLo = std::fmin(azLo, x.azimuth);
        azHi = std::fmax(azHi, x.azimuth);
    }
    WB_CHECK(lo >= 1.5 && hi < 2.5 && hi - lo > 0.9);
    WB_CHECK(azLo >= 0.0 && azHi < 2 * kPi && azHi - azLo > 5.0);
    // A fixed entry yaw and no other draws gives no scatter at all.
    mc::Spread none;
    none.psi0MinDeg = none.psi0MaxDeg = 2.0;
    none.randomAzimuth = none.randomFragRoll = none.boneRandomness = false;
    const mc::Summary z = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 20, 3, none);
    WB_CHECK_NEAR(z.depth.sd, 0.0, 1e-12);
    WB_CHECK_NEAR(z.depth.p50, core.PenetrateHomogeneous(Fmj9(), Gel()).depth, 1e-12);
}

WB_TEST(montecarlo, larger_entry_yaw_stops_sooner) {
    // Yaw grows from ψ0, so a larger entry yaw tumbles earlier and the stopping depth is shorter: the scatter
    // of depth comes from ψ0 and is negatively correlated with it.
    const Core core;
    const mc::Summary s = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 300, 11);
    double mx = 0, my = 0;
    for (const mc::Shot& x : s.shots) mx += x.psi0, my += x.depth;
    mx /= static_cast<double>(s.shots.size());
    my /= static_cast<double>(s.shots.size());
    double cov = 0;
    for (const mc::Shot& x : s.shots) cov += (x.psi0 - mx) * (x.depth - my);
    WB_CHECK(cov < 0.0);
    WB_CHECK(s.depth.p95 > s.depth.p05);
    WB_CHECK(s.depth.p05 <= s.depth.p50 && s.depth.p50 <= s.depth.p95);
}

WB_TEST(montecarlo, median_converges) {
    const Core core;
    const double m400 = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 400, 5).depth.p50;
    const double m1600 = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 1600, 6).depth.p50;
    WB_CHECK_REL(m400, m1600, 5e-3);
}

WB_TEST(montecarlo, sensitivity_matches_the_model_structure) {
    const Core core;
    const auto rows = mc::Sensitivity(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{});
    WB_CHECK(rows.size() == mc::PenetrationFactors().size());
    for (const mc::SensitivityRow& r : rows) {
        WB_CHECK(r.elasticity.size() == mc::DefaultOutputs().size());
        if (r.factor == "pCav") WB_CHECK_NEAR(r.elasticity[2], -0.5, 0.02);  // cavity radius ∝ pCav^(-1/2)
        if (r.factor == "cdSphere" || r.factor == "cdSpitzer" || r.factor == "cdHP" || r.factor == "cdFlat")
            WB_CHECK_NEAR(r.elasticity[0], 0.0, 0.0);               // not used by a round-nose bullet
        if (r.factor == "cdSide") WB_CHECK(r.elasticity[0] < 0.0);  // more side drag, shorter path
    }
    // A sphere depends on cdSphere and nothing about yaw.
    const auto bb = mc::Sensitivity(core, SteelBB(180), kGel, {0, 0, 0}, {1, 0, 0}, Options{});
    for (const mc::SensitivityRow& r : bb) {
        if (r.factor == "cdSphere") WB_CHECK(r.elasticity[0] < -0.05);
        if (r.factor == "cdSide" || r.factor == "kLift") WB_CHECK_NEAR(r.elasticity[0], 0.0, 0.0);
    }
}

WB_TEST(montecarlo, thread_count_does_not_change_the_result) {
    const Core core;
    const mc::Summary one =
        mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 37, 11, mc::Spread{}, 1);
    const mc::Summary four =
        mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 37, 11, mc::Spread{}, 4);
    const mc::Summary many =
        mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 37, 11, mc::Spread{}, 64);
    WB_CHECK(one.shots.size() == 37 && four.shots.size() == 37 && many.shots.size() == 37);
    bool same = true;
    for (size_t i = 0; i < one.shots.size(); ++i) {
        same = same && one.shots[i].depth == four.shots[i].depth && one.shots[i].psi0 == four.shots[i].psi0 &&
               one.shots[i].maxCavD == four.shots[i].maxCavD && one.shots[i].depth == many.shots[i].depth;
    }
    WB_CHECK(same);
    WB_CHECK(one.depth.p50 == four.depth.p50 && one.maxCavD.p95 == many.maxCavD.p95);
}

WB_TEST(montecarlo, a_single_shot_can_be_reproduced_alone) {
    const Core core;
    const mc::Summary s = mc::RunMonteCarlo(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 25, 5);
    const mc::Shot x = mc::SimulateShot(core, Fmj9(), kGel, {0, 0, 0}, {1, 0, 0}, Options{}, 5, 17);
    WB_CHECK(x.depth == s.shots[17].depth && x.psi0 == s.shots[17].psi0 && x.azimuth == s.shots[17].azimuth);
}
