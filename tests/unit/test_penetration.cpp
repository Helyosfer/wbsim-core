// SPDX-License-Identifier: MIT
// Behaviour of the penetration integrator (Core::Penetrate) on simple, analysable targets.
#include <wbsim/BallisticCore.h>

#include "harness.h"

using namespace wb;

namespace {
double SumEnergy(const Result& r) {
    double s = 0;
    for (double e : r.energyByTissue) s += e;
    return s;
}
// Gelatin slab of given thickness along +x starting at x = 0.
TissueSampler Slab(const TissueParams& t, double thickness) {
    return [&t, thickness](const Vec3& p) -> Sample {
        if (p.x < 0 || p.x >= thickness) return {};
        return {&t, {-1, 0, 0}};
    };
}
}  // namespace

WB_TEST(penetration, stops_at_finite_depth) {
    const Core core;
    const Result r = core.PenetrateHomogeneous(Fmj9(), Gelatin10());
    WB_CHECK(!r.exited);
    WB_CHECK(r.depth > 0.2 && r.depth < 1.5);
    WB_CHECK(r.vEnd <= 1.0);
    WB_CHECK(r.segments.size() == 1);
}

WB_TEST(penetration, depth_increases_with_velocity) {
    const Core core;
    double prev = 0;
    for (double v = 80; v <= 320; v += 20) {
        const double d = core.PenetrateHomogeneous(SteelBB(v), Gelatin10()).depth;
        WB_CHECK(d > prev);
        prev = d;
    }
}

WB_TEST(penetration, energy_is_conserved) {
    const Core core;
    const ProjectileParams ps[] = {SteelBB(180), Fmj9(), Jhp9(), Lrn38(), Fmj45()};
    for (const ProjectileParams& p : ps) {
        const Result r = core.PenetrateHomogeneous(p, Gelatin10());
        // Mass does not change without fragmentation, so E0 = Eend + deposited.
        WB_CHECK_REL(r.E0, r.Eend + SumEnergy(r), 1e-9);
        WB_CHECK_NEAR(r.mEnd, p.m, 0.0);
    }
}

WB_TEST(penetration, short_slab_is_perforated) {
    const Core core;
    const TissueParams gel = Gelatin10();
    Options o;
    const Result r = core.Penetrate(Fmj9(), Slab(gel, 0.10), {0, 0, 0}, {1, 0, 0}, o);
    WB_CHECK(r.exited);
    WB_CHECK(r.vEnd > 200 && r.vEnd < Fmj9().v);
    WB_CHECK(r.depth >= 0.10 && r.depth <= 0.10 + o.dx * 1.000001);  // stops at the first step outside
    WB_CHECK_REL(r.E0, r.Eend + SumEnergy(r), 1e-9);
    WB_CHECK(r.segments.size() == 1 && r.segments[0].exited);
}

WB_TEST(penetration, empty_space_deposits_nothing) {
    const Core core;
    const Result r = core.Penetrate(Fmj9(), [](const Vec3&) { return Sample{}; }, {0, 0, 0}, {1, 0, 0});
    WB_CHECK(r.exited);
    WB_CHECK_NEAR(r.depth, 0.0, 0.0);
    WB_CHECK_NEAR(r.Eend, r.E0, 0.0);
}

WB_TEST(penetration, sphere_does_not_yaw_or_deflect) {
    const Core core;
    const Result r = core.PenetrateHomogeneous(SteelBB(200), Gelatin10());
    WB_CHECK_NEAR(r.maxYaw, 0.0, 0.0);
    WB_CHECK_NEAR(r.theta, 0.0, 1e-12);
}

WB_TEST(penetration, yaw_follows_the_analytic_law) {
    // dψ/dx = sin ψ / Lg  ⇒  tan(ψ/2) = tan(ψ0/2)·exp(x/Lg). In gelatin ρ = ρ_ref, so Lg_eff = Lg.
    const Core core;
    ProjectileParams p = Fmj9();
    Options o;
    o.recordEvery = 1;
    o.maxLen = 0.30;
    const TissueParams gel = Gelatin10();
    const Result r = core.Penetrate(p, [&gel](const Vec3&) { return Sample{&gel, {}}; }, {0, 0, 0}, {1, 0, 0}, o);
    WB_CHECK(r.steps.size() > 100);
    for (size_t i = 0; i < r.steps.size(); i += 50) {
        const StepRecord& s = r.steps[i];
        const double expected = 2.0 * std::atan(std::tan(0.5 * p.psi0) * std::exp(s.s / p.yawLen));
        WB_CHECK_REL(s.psi, expected, 1e-9);
    }
}

WB_TEST(penetration, step_records_are_consistent) {
    const Core core;
    Options o;
    o.recordEvery = 4;
    const TissueParams gel = Gelatin10();
    const Result r = core.Penetrate(Fmj9(), [&gel](const Vec3&) { return Sample{&gel, {}}; }, {0, 0, 0}, {1, 0, 0}, o);
    WB_CHECK(!r.steps.empty());
    double prevS = 0, prevV = Fmj9().v;
    for (const StepRecord& s : r.steps) {
        WB_CHECK(s.s > prevS);
        WB_CHECK(s.v <= prevV);
        WB_CHECK(s.force > 0 && s.cavR >= 0 && s.crushA > 0);
        WB_CHECK(s.tissueId == gel.id);
        prevS = s.s;
        prevV = s.v;
    }
}

WB_TEST(penetration, per_tissue_bookkeeping) {
    const Core core;
    const TissueParams skin = Skin(3), muscle = Muscle(10);
    auto sampler = [&](const Vec3& p) -> Sample {
        if (p.x < 0) return {};
        if (p.x < 0.003) return {&skin, {-1, 0, 0}};
        return {&muscle, {}};
    };
    const Result r = core.Penetrate(Fmj9(), sampler, {0, 0, 0}, {1, 0, 0});
    WB_CHECK_NEAR(r.pathByTissue[3], 0.003, 2.5e-4 + 1e-12);
    WB_CHECK_NEAR(r.firstSByTissue[3], 0.0, 0.0);
    WB_CHECK(r.firstSByTissue[10] >= 0.0028);
    WB_CHECK_NEAR(r.pathByTissue[3] + r.pathByTissue[10], r.depth, 1e-9);
    WB_CHECK(r.energyByTissue[3] > 0 && r.energyByTissue[10] > r.energyByTissue[3]);
    WB_CHECK_REL(r.E0, r.Eend + SumEnergy(r), 1e-9);
}

WB_TEST(penetration, out_of_range_tissue_id_is_ignored_safely) {
    const Core core;
    TissueParams t = Gelatin10();
    t.id = 1000;  // beyond Options::maxTissueId: integrates, but is not book-kept
    const Result r = core.PenetrateHomogeneous(Fmj9(), t);
    WB_CHECK(r.depth > 0.2);
    WB_CHECK_NEAR(SumEnergy(r), 0.0, 0.0);
}

WB_TEST(penetration, ricochet_from_the_surface_happens_once) {
    // Regression: a shot starting on the surface of a bone plate at a grazing angle used to ricochet on the
    // same spot up to the 3-ricochet guard and then "perforate" with the reduced velocity.
    const Core core;
    const TissueParams skull = SkullVault(1), brain = Brain(4);
    auto plate = [&](const Vec3& p) -> Sample {
        if (p.x < 0 || p.x > 0.126) return {};
        return p.x < 0.006 ? Sample{&skull, {-1, 0, 0}} : Sample{&brain, {}};
    };
    ProjectileParams p = Lrn38();
    p.v = 150;
    const Vec3 dir{std::cos(Rad(75)), std::sin(Rad(75)), 0};
    const Result r = core.Penetrate(p, plate, {0, 0, 0}, dir);
    WB_CHECK(r.boneEvents.size() == 1);
    WB_CHECK(!r.boneEvents.empty() && r.boneEvents[0].kind == EBoneEvent::Ricochet);
    WB_CHECK_REL(r.vEnd, 150.0 * std::sin(Rad(75)), 1e-9);  // the normal velocity component is lost
    WB_CHECK(r.exited && r.endDir.x < 0);                   // it leaves the plate
}

WB_TEST(penetration, decimated_trace_is_a_subsample_of_the_full_trace) {
    // recordEvery = N keeps every N-th step record: the same records as the full trace, and the run itself is
    // unchanged by recording.
    const Core core;
    const TissueParams gel = Gelatin10();
    const TissueSampler s = [&gel](const Vec3&) { return Sample{&gel, {}}; };
    Options full, dec, none;
    full.recordEvery = 1;
    dec.recordEvery = 7;
    const Result a = core.Penetrate(Fmj9(), s, {0, 0, 0}, {1, 0, 0}, full);
    const Result b = core.Penetrate(Fmj9(), s, {0, 0, 0}, {1, 0, 0}, dec);
    const Result c = core.Penetrate(Fmj9(), s, {0, 0, 0}, {1, 0, 0}, none);
    WB_CHECK(c.steps.empty());
    WB_CHECK(b.steps.size() == a.steps.size() / 7);
    bool same = true;
    for (size_t i = 0; i < b.steps.size(); ++i) {
        const StepRecord& x = a.steps[7 * i + 6];
        const StepRecord& y = b.steps[i];
        same = same && x.s == y.s && x.v == y.v && x.psi == y.psi && x.force == y.force && x.cavR == y.cavR;
    }
    WB_CHECK(same);
    WB_CHECK(a.depth == c.depth && a.vEnd == c.vEnd && a.theta == c.theta && a.maxCavD == c.maxCavD);
    WB_CHECK(b.depth == c.depth && b.maxYaw == c.maxYaw);
}
