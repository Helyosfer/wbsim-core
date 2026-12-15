// SPDX-License-Identifier: MIT
// Physical invariants (property tests): conservation, convergence, monotonicity, symmetry, reproducibility,
// robustness. Each holds for every preset or over a randomized sweep, not just one hand-picked case.
#include <wbsim/BallisticCore.h>

#include <cstdint>
#include <utility>

#include "harness.h"

using namespace wb;

namespace {
struct Named {
    const char* name;
    ProjectileParams p;
};
std::vector<Named> AllProjectiles() {
    return {{"SteelBB", SteelBB(180)}, {"Lrn38", Lrn38()}, {"Fmj9", Fmj9()}, {"Sig357Fn", Sig357Fn()},
            {"Jhp9", Jhp9()},          {"Fmj45", Fmj45()}, {"M193", M193()}, {"Fmj762x39", Fmj762x39()}};
}
double Deposited(const Result& r) {
    double s = 0;
    for (double e : r.energyByTissue) s += e;
    return s;
}
bool Finite(const Result& r) {
    const double xs[] = {r.depth, r.E0,       r.Eend,     r.mEnd,     r.vEnd,     r.maxCavD,  r.maxYaw,   r.crushVol,
                         r.theta, r.expanded, r.endPos.x, r.endPos.y, r.endPos.z, r.endDir.x, r.endDir.y, r.endDir.z};
    for (double x : xs)
        if (!std::isfinite(x)) return false;
    for (double e : r.energyByTissue)
        if (!std::isfinite(e)) return false;
    return true;
}
// Deterministic xorshift for parameter sweeps (the library's own RNGs are tested elsewhere).
struct Sweep {
    uint64_t s;
    double U() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);
    }
    double In(double lo, double hi) { return lo + (hi - lo) * U(); }
};
}  // namespace

WB_TEST(invariants, energy_balance_for_every_preset) {
    const Core core;
    for (const TissueParams& t : {Gelatin10(), Muscle(), Liver(), Lung(), Fat()}) {
        for (const Named& n : AllProjectiles()) {
            const Result r = core.PenetrateHomogeneous(n.p, t);
            if (!r.fragmented) {
                WB_CHECK_REL(r.E0, r.Eend + Deposited(r), 1e-9);
            } else {
                // Fragmentation sheds mass; the shed fragments carry kinetic energy out of the bookkeeping.
                WB_CHECK(r.E0 > r.Eend + Deposited(r));
                WB_CHECK(r.mEnd < n.p.m);
            }
            WB_CHECK(r.Eend >= 0.0 && Deposited(r) >= 0.0);
        }
    }
}

WB_TEST(invariants, step_size_convergence) {
    // Halving the default step (0.25 mm) moves the stopping depth by less than 0.5 % for every preset.
    const Core core;
    for (const Named& n : AllProjectiles()) {
        const double d1 = core.PenetrateHomogeneous(n.p, Gelatin10(), 2.0, 2.5e-4).depth;
        const double d2 = core.PenetrateHomogeneous(n.p, Gelatin10(), 2.0, 1.25e-4).depth;
        WB_CHECK_REL(d1, d2, 5e-3);
    }
}

WB_TEST(invariants, monotonic_in_velocity_mass_and_sectional_density) {
    const Core core;
    // A nose-forward projectile (no yaw) isolates the drag law: more speed, more mass, smaller area → deeper.
    ProjectileParams base = Fmj9();
    base.yawLen = kNoYaw;
    double prev = 0;
    for (double v = 150; v <= 600; v += 50) {
        ProjectileParams p = base;
        p.v = v;
        const double d = core.PenetrateHomogeneous(p, Gelatin10()).depth;
        WB_CHECK(d > prev);
        prev = d;
    }
    prev = 0;
    for (double k = 0.5; k <= 2.0; k += 0.25) {
        ProjectileParams p = base;
        p.m = base.m * k;
        const double d = core.PenetrateHomogeneous(p, Gelatin10()).depth;
        WB_CHECK(d > prev);
        prev = d;
    }
    prev = 1e9;
    for (double k = 0.8; k <= 1.6; k += 0.1) {
        ProjectileParams p = base;
        p.d = base.d * k;  // same mass, larger diameter: lower sectional density
        const double d = core.PenetrateHomogeneous(p, Gelatin10()).depth;
        WB_CHECK(d < prev);
        prev = d;
    }
}

WB_TEST(invariants, stronger_or_denser_tissue_stops_sooner) {
    const Core core;
    double prev = 1e9;
    for (double sigma = 1e6; sigma <= 10e6; sigma += 1e6) {
        TissueParams t = Gelatin10();
        t.sigma = sigma;
        const double d = core.PenetrateHomogeneous(SteelBB(200), t).depth;
        WB_CHECK(d < prev);
        prev = d;
    }
    prev = 1e9;
    for (double rho = 800; rho <= 1600; rho += 100) {
        TissueParams t = Gelatin10();
        t.rho = rho;
        const double d = core.PenetrateHomogeneous(SteelBB(200), t).depth;
        WB_CHECK(d < prev);
        prev = d;
    }
}

WB_TEST(invariants, rotation_and_translation_invariance) {
    // The same homogeneous half-space shot from any direction and origin gives the same scalar outcome.
    const Core core;
    const TissueParams gel = Gelatin10();
    const Result ref = core.PenetrateHomogeneous(Fmj9(), gel);
    const Vec3 dirs[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, 0, -1}, {1, 1, 0}, {0.3, -0.5, 0.8}};
    for (const Vec3& d0 : dirs) {
        const Vec3 d = d0.Norm(), origin{0.7, -2.0, 3.1};
        auto halfSpace = [&](const Vec3& p) -> Sample {
            if ((p - origin).Dot(d) < -1e-12) return {};
            return {&gel, d * -1.0};
        };
        const Result r = core.Penetrate(Fmj9(), halfSpace, origin, d);
        WB_CHECK_REL(r.depth, ref.depth, 1e-9);
        WB_CHECK_REL(r.maxYaw, ref.maxYaw, 1e-9);
        WB_CHECK_REL(r.theta, ref.theta, 1e-6);
        WB_CHECK_REL(r.maxCavD, ref.maxCavD, 1e-9);
        // The end point lies at path length ≈ depth from the origin (deflection bends the path only slightly).
        WB_CHECK((r.endPos - origin).Len() <= r.depth + 1e-9);
    }
}

WB_TEST(invariants, mirror_symmetry_of_the_yaw_plane) {
    // Yaw azimuth φ and φ + π deflect to opposite sides by the same amount.
    const Core core;
    const TissueParams gel = Gelatin10();
    auto sampler = [&](const Vec3& p) -> Sample { return p.x < 0 ? Sample{} : Sample{&gel, {-1, 0, 0}}; };
    Options a, b;
    a.yawAzimuth = 0.4;
    b.yawAzimuth = 0.4 + kPi;
    const Result ra = core.Penetrate(Fmj9(), sampler, {0, 0, 0}, {1, 0, 0}, a);
    const Result rb = core.Penetrate(Fmj9(), sampler, {0, 0, 0}, {1, 0, 0}, b);
    WB_CHECK_REL(ra.depth, rb.depth, 1e-12);
    WB_CHECK_NEAR(ra.endPos.y, -rb.endPos.y, 1e-9);
    WB_CHECK_NEAR(ra.endPos.z, -rb.endPos.z, 1e-9);
    WB_CHECK(std::fabs(ra.endPos.y) + std::fabs(ra.endPos.z) > 1e-4);  // it really deflects
}

WB_TEST(invariants, seeded_runs_are_reproducible) {
    const Core core;
    const TissueParams skin = Skin(3), skull = SkullVault(1), brain = Brain(4);
    auto head = [&](const Vec3& p) -> Sample {
        if (p.x < 0 || p.x > 0.16) return {};
        if (p.x < 0.004) return {&skin, {-1, 0, 0}};
        if (p.x < 0.010) return {&skull, {-1, 0, 0}};
        if (p.x < 0.150) return {&brain, {}, 0.07};
        if (p.x < 0.156) return {&skull, {1, 0, 0}};
        return {&skin, {1, 0, 0}};
    };
    auto run = [&](uint64_t seed) {
        Sweep rng{seed};
        Options o;
        o.rng = [&rng]() { return rng.U(); };
        return core.Penetrate(Fmj9(), head, {0, 0, 0}, {1, 0, 0}, o);
    };
    const Result a = run(99), b = run(99), c = run(100);
    WB_CHECK(a.boneEvents.size() == b.boneEvents.size() && !a.boneEvents.empty());
    WB_CHECK(a.depth == b.depth && a.vEnd == b.vEnd && a.theta == b.theta);
    for (size_t i = 0; i < a.boneEvents.size() && i < b.boneEvents.size(); ++i)
        WB_CHECK(a.boneEvents[i].departureD == b.boneEvents[i].departureD);
    bool differs = false;
    for (size_t i = 0; i < a.boneEvents.size() && i < c.boneEvents.size(); ++i)
        differs = differs || a.boneEvents[i].departureD != c.boneEvents[i].departureD;
    WB_CHECK(differs);  // the seed matters (bevel ratio is drawn)
}

WB_TEST(invariants, randomized_inputs_stay_finite) {
    const Core core;
    Sweep rng{20261215};
    for (int i = 0; i < 400; ++i) {
        ProjectileParams p;
        p.d = rng.In(2e-3, 15e-3);
        p.m = rng.In(0.2e-3, 30e-3);
        p.L = std::fmax(p.d, rng.In(2e-3, 40e-3));
        p.v = rng.In(1.5, 1500);
        p.psi0 = rng.In(0.0, Rad(10.0));
        p.yawLen = rng.U() < 0.3 ? kNoYaw : rng.In(0.01, 0.3);
        p.nose = static_cast<ENose>(static_cast<int>(rng.In(0, 4.999)));
        if (rng.U() < 0.2) {
            p.hasExp = true;
            p.exp = {rng.In(1.0, 2.5), rng.In(0, 500), rng.In(0.005, 0.05)};
        }
        if (rng.U() < 0.2) {
            p.frag.enabled = true;
            p.frag.v50 = rng.In(300, 1000);
        }
        TissueParams t = Gelatin10();
        t.rho = rng.In(1.0, 2500);
        t.sigma = rng.In(0, 1e8);
        Options o;
        o.maxLen = 1.0;
        const Result r = core.PenetrateHomogeneous(p, t, o.maxLen);
        WB_CHECK(Finite(r));
        WB_CHECK(r.depth <= o.maxLen + 1e-3);
        WB_CHECK(r.Eend <= r.E0 * (1 + 1e-12));
    }
}

WB_TEST(invariants, extreme_inputs_terminate) {
    const Core core;
    ProjectileParams slow = Fmj9();
    slow.v = 0.5;  // below the 1 m/s stop speed: nothing happens
    const Result r0 = core.PenetrateHomogeneous(slow, Gelatin10());
    WB_CHECK_NEAR(r0.depth, 0.0, 0.0);
    TissueParams steelLike = Gelatin10();
    steelLike.sigma = 1e10;
    steelLike.rho = 8000;
    const Result r1 = core.PenetrateHomogeneous(Fmj9(), steelLike);
    WB_CHECK(r1.depth <= 2e-3 && Finite(r1));
    TissueParams air = Airway();
    const Result r2 = core.PenetrateHomogeneous(Fmj9(), air, 0.5);
    WB_CHECK(r2.depth >= 0.5 - 1e-9 && Finite(r2));  // safety limit ends the run
    // Many very thin alternating layers.
    const TissueParams a = Muscle(10), b = Fat(25);
    auto layers = [&](const Vec3& p) -> Sample {
        if (p.x < 0) return {};
        return (static_cast<int>(p.x / 3e-4) % 2) ? Sample{&a, {-1, 0, 0}} : Sample{&b, {-1, 0, 0}};
    };
    const Result r3 = core.Penetrate(Fmj9(), layers, {0, 0, 0}, {1, 0, 0});
    WB_CHECK(Finite(r3) && r3.depth > 0.1 && r3.depth < 1.5);
    // A coarse step still terminates and stays finite.
    const Result r4 = core.PenetrateHomogeneous(Fmj9(), Gelatin10(), 2.0, 0.02);
    WB_CHECK(Finite(r4) && r4.depth > 0.3);
}

WB_TEST(invariants, chained_targets_equal_one_target) {
    // Two 15 cm blocks, the second started from the first's end state, equal one 30 cm block.
    const Core core;
    const TissueParams gel = Gelatin10();
    for (const Named& n : AllProjectiles()) {
        if (n.p.frag.enabled) continue;  // fragmentation draw is made once per shot; covered in validate.cpp
        Options one;
        one.maxLen = 0.30;
        const Result whole =
            core.Penetrate(n.p, [&](const Vec3&) { return Sample{&gel, {}}; }, {0, 0, 0}, {1, 0, 0}, one);
        Options first;
        first.maxLen = 0.15;
        const Result a =
            core.Penetrate(n.p, [&](const Vec3&) { return Sample{&gel, {}}; }, {0, 0, 0}, {1, 0, 0}, first);
        if (a.vEnd <= 1.0) continue;  // stopped inside the first block
        Options second;
        second.maxLen = 0.15;
        second.carry = &a.endState;
        const Result b =
            core.Penetrate(n.p, [&](const Vec3&) { return Sample{&gel, {}}; }, {0, 0, 0}, {1, 0, 0}, second);
        WB_CHECK_REL(b.Eend, whole.Eend, 1e-6);
    }
}

WB_TEST(invariants, max_length_is_not_overshot) {
    // Regression: s accumulates o.dx in floating point; for maxLen = N·dx it could end a rounding error below
    // maxLen and take step N+1. A 30 cm run with 0.25 mm steps must take exactly 1200 steps.
    const Core core;
    const TissueParams gel = Gelatin10();
    for (double len : {0.05, 0.10, 0.15, 0.30, 0.45}) {
        Options o;
        o.maxLen = len;
        o.recordEvery = 1;
        ProjectileParams p = Fmj762x39();  // fast enough not to stop inside 45 cm
        const Result r = core.Penetrate(p, [&](const Vec3&) { return Sample{&gel, {}}; }, {0, 0, 0}, {1, 0, 0}, o);
        WB_CHECK(r.steps.size() == static_cast<size_t>(std::lround(len / o.dx)));
        WB_CHECK_NEAR(r.depth, len, 1e-9);
    }
}
