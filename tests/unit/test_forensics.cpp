// SPDX-License-Identifier: MIT
// Rule-based forensic helpers: range-of-fire classes, shotgun pattern tables, cartridge-case RNG.
#include <wbsim/forensics/range_of_fire.h>
#include <wbsim/forensics/shotgun.h>

#include "harness.h"

using namespace wb;

WB_TEST(rof, class_boundaries_follow_the_thresholds) {
    const rof::Constants C;
    using rof::Cls;
    for (rof::Weapon w : {rof::Weapon::Pistol, rof::Weapon::Revolver, rof::Weapon::Rifle}) {
        for (rof::Barrel b : {rof::Barrel::Short, rof::Barrel::Medium, rof::Barrel::Long}) {
            for (rof::Powder p : {rof::Powder::Flake, rof::Powder::FlattenedBall, rof::Powder::Ball}) {
                const double soot = rof::SootThresholdCm(C, w, b), stip = rof::StippleThresholdCm(C, w, p);
                WB_CHECK(C.nearContactMaxCm < soot && soot < stip);
                WB_CHECK(rof::Classify(C, w, p, b, 0.0) == Cls::Contact);
                WB_CHECK(rof::Classify(C, w, p, b, 0.5 * C.nearContactMaxCm) == Cls::NearContact);
                WB_CHECK(rof::Classify(C, w, p, b, soot) == Cls::Close);
                WB_CHECK(rof::Classify(C, w, p, b, soot + 0.01) == Cls::Intermediate);
                WB_CHECK(rof::Classify(C, w, p, b, stip) == Cls::Intermediate);
                WB_CHECK(rof::Classify(C, w, p, b, stip + 0.01) == Cls::Distant);
            }
        }
    }
}

WB_TEST(rof, silencer_shifts_one_class_further) {
    const rof::Constants C;
    using rof::Cls;
    const auto w = rof::Weapon::Pistol;
    const auto p = rof::Powder::Flake;
    const auto b = rof::Barrel::Medium;
    WB_CHECK(rof::Classify(C, w, p, b, 10.0, true) == Cls::Intermediate);
    WB_CHECK(rof::Classify(C, w, p, b, 40.0, true) == Cls::Distant);
    WB_CHECK(rof::Classify(C, w, p, b, 0.0, true) == Cls::Contact);
}

WB_TEST(rof, caseless_weapons_leave_no_residue) {
    const rof::Constants C;
    WB_CHECK(rof::Classify(C, rof::Weapon::None, rof::Powder::Ball, rof::Barrel::Medium, 5.0) == rof::Cls::Distant);
    WB_CHECK(rof::Classify(C, rof::Weapon::None, rof::Powder::Ball, rof::Barrel::Medium, 0.0) == rof::Cls::Contact);
}

WB_TEST(shotgun, table_points_are_reproduced) {
    const shotgun::Constants C;
    for (shotgun::Choke c : {shotgun::Choke::Cylinder, shotgun::Choke::Half, shotgun::Choke::Full}) {
        const shotgun::Point* T = shotgun::Table(c);
        for (int i = 0; i < shotgun::kTableN; ++i) {
            const shotgun::Band b = shotgun::DiameterAt(C, c, T[i].m);
            WB_CHECK_NEAR(b.meanCm, T[i].meanCm, 1e-9);
            WB_CHECK_NEAR(b.sdCm, T[i].sdCm, 1e-9);
            WB_CHECK_NEAR(shotgun::MeanDistanceM(C, c, T[i].meanCm), T[i].m, 1e-9);
        }
    }
}

WB_TEST(shotgun, single_mass_and_monotonic_growth) {
    const shotgun::Constants C;
    WB_CHECK(shotgun::IsSingleMass(C, 0.5) && shotgun::IsSingleMass(C, 1.0) && !shotgun::IsSingleMass(C, 1.01));
    WB_CHECK_NEAR(shotgun::DiameterAt(C, shotgun::Choke::Full, 0.3).meanCm, C.singleMassCm, 0.0);
    for (shotgun::Choke c : {shotgun::Choke::Cylinder, shotgun::Choke::Half, shotgun::Choke::Full}) {
        double prev = 0;
        for (double d = 1.0; d <= 40.0; d += 0.5) {
            const double m = shotgun::DiameterAt(C, c, d).meanCm;
            WB_CHECK(m >= prev);
            prev = m;
        }
    }
    // A tighter choke never gives a wider mean pattern beyond 5 m.
    for (double d = 5.0; d <= 40.0; d += 5.0)
        WB_CHECK(shotgun::DiameterAt(C, shotgun::Choke::Full, d).meanCm <=
                 shotgun::DiameterAt(C, shotgun::Choke::Cylinder, d).meanCm);
}

WB_TEST(shotgun, inverse_range_contains_the_true_distance) {
    const shotgun::Constants C;
    for (double d = 2.0; d <= 35.0; d += 3.0) {
        const double dia = shotgun::DiameterAt(C, shotgun::Choke::Half, d).meanCm;
        const shotgun::Range r = shotgun::DistanceFromDiameter(C, shotgun::Choke::Half, dia, C.bandK);
        WB_CHECK(r.found);
        WB_CHECK(r.loM <= d + 0.01 && d - 0.01 <= r.hiM);
    }
}

WB_TEST(shotgun, oblique_geometry_round_trips) {
    for (double a = 10.0; a <= 90.0; a += 10.0) {
        const double major = shotgun::ObliqueMajorCm(10.0, a);
        WB_CHECK(major >= 10.0 - 1e-12);
        WB_CHECK_NEAR(shotgun::AngleFromAxesDeg(10.0, major), a, 1e-9);
    }
}

WB_TEST(shotgun, pattern_is_deterministic_and_strays_are_excluded) {
    const shotgun::Constants C;
    const auto a = shotgun::Pattern(C, 20.0, 9, 2, 90.0, 12345);
    const auto b = shotgun::Pattern(C, 20.0, 9, 2, 90.0, 12345);
    const auto c = shotgun::Pattern(C, 20.0, 9, 2, 90.0, 12346);
    WB_CHECK(a.size() == 9);
    bool same = true, differs = false;
    for (size_t i = 0; i < a.size(); ++i) {
        same = same && a[i].xCm == b[i].xCm && a[i].yCm == b[i].yCm;
        differs = differs || a[i].xCm != c[i].xCm;
    }
    WB_CHECK(same);
    WB_CHECK(differs);
    const shotgun::Measure m = shotgun::MeasurePattern(a);
    WB_CHECK(m.counted == 7);
    WB_CHECK(m.meanCm > 0 && m.maxRadiusCm > 0);
    for (const auto& p : a)
        if (p.stray) WB_CHECK(std::hypot(p.xCm, p.yCm) >= C.strayMinPerDiameter * 20.0 - 1e-9);
    WB_CHECK(shotgun::Pattern(C, 20.0, 0, 0, 90.0, 1).empty());
}

WB_TEST(casing, rng_is_reproducible_and_in_range) {
    casing::Rng a(42), b(42);
    double sum = 0;
    const int n = 20000;
    for (int i = 0; i < n; ++i) {
        const double u = a.U();
        WB_CHECK(u >= 0.0 && u < 1.0);
        WB_CHECK(u == b.U());
        sum += u;
    }
    WB_CHECK_NEAR(sum / n, 0.5, 0.01);
    casing::Rng t(7);
    for (int i = 0; i < 1000; ++i) {
        const double x = t.TruncNormal(0.0, 1.0, -0.5, 0.5);
        WB_CHECK(x >= -0.5 && x <= 0.5);
        const double y = t.Triangular(1.0, 2.0, 5.0);
        WB_CHECK(y >= 1.0 && y <= 5.0);
    }
}
