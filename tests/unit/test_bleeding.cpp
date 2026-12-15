// SPDX-License-Identifier: MIT
// Damage and bleeding: analytic cases of the blood-loss integrator and the source finder.
#include <wbsim/BallisticCore.h>

#include "harness.h"

using namespace wb;

WB_TEST(bleeding, constant_source_before_pressure_drop_is_linear) {
    const BleedingConstants BC;
    BleedingSource s;
    s.rate0 = 1e-6;  // 1 mL/s
    BleedingScenario sc;
    sc.horizon = 600;  // 600 mL of 4.9 L: below mapDropStart, pressure stays at baseline
    const BleedingTimeline tl = SimulateBleeding(BC, {s}, sc);
    WB_CHECK_REL(tl.bloodVolume, 70e-6 * 70.0, 1e-12);
    WB_CHECK_REL(tl.totalLoss, s.rate0 * (sc.horizon + BC.dt), 1e-9);  // t = 0 … horizon inclusive
    WB_CHECK_REL(tl.integratedSourceLoss, tl.totalLoss, 1e-12);
    WB_CHECK(tl.totalLoss / tl.bloodVolume < BC.classII && tl.tClassII < 0);  // ~12 %: still class I
}

WB_TEST(bleeding, class_times_are_ordered) {
    const BleedingConstants BC;
    BleedingSource s;
    s.rate0 = 5e-6;
    const BleedingTimeline tl = SimulateBleeding(BC, {s}, BleedingScenario{});
    WB_CHECK(tl.tClassII > 0);
    WB_CHECK(tl.tClassIII > tl.tClassII);
    WB_CHECK(tl.tShock == tl.tClassIII);  // shock sign is the onset of class III by definition
    // Pressure reaches zero at mapZeroAt; loss can never exceed that fraction of blood volume.
    WB_CHECK(tl.totalLoss <= BC.mapZeroAt * tl.bloodVolume + s.rate0 * BC.dt);
}

WB_TEST(bleeding, tourniquet_stops_limb_sources_only) {
    const BleedingConstants BC;
    BleedingSource limb, trunk;
    limb.rate0 = 2e-6;
    limb.limb = true;
    trunk.rate0 = 1e-6;
    BleedingScenario sc;
    sc.horizon = 600;
    sc.tourniquetTime = 60;
    const BleedingTimeline tl = SimulateBleeding(BC, {limb, trunk}, sc);
    WB_CHECK(tl.tourniquetApplied);
    WB_CHECK_REL(tl.lossBySource[0], limb.rate0 * sc.tourniquetTime, 1e-9);
    WB_CHECK_REL(tl.lossBySource[1], trunk.rate0 * (sc.horizon + BC.dt), 1e-9);
    WB_CHECK_REL(tl.lossAtTourniquet, (limb.rate0 + trunk.rate0) * sc.tourniquetTime, 1e-9);
}

WB_TEST(bleeding, orifice_flow_scales_with_root_pressure) {
    const BleedingConstants BC;
    const double A = 1e-5;
    const double q1 = VesselOrificeFlow(BC, A, 10e3), q4 = VesselOrificeFlow(BC, A, 40e3);
    WB_CHECK_REL(q4, 2.0 * q1, 1e-12);
    WB_CHECK_NEAR(VesselOrificeFlow(BC, A, -5.0), 0.0, 0.0);  // negative pressure gives no flow
    WB_CHECK_REL(VesselOrificeFlow(BC, 2 * A, 10e3), 2.0 * q1, 1e-12);
}

WB_TEST(bleeding, transected_artery_becomes_a_capped_source) {
    const Core core;
    const BleedingConstants BC;
    const TissueParams muscle = Muscle(10), artery = FemoralArtery(16);
    auto thigh = [&](const Vec3& p) -> Sample {
        if (p.x < 0 || p.x > 0.15) return {};
        if (p.x > 0.06 && p.x < 0.07) return {&artery, {}};
        return {&muscle, {}};
    };
    const Result r = core.Penetrate(Fmj9(), thigh, {0, 0, 0}, {1, 0, 0});
    std::vector<const TissueParams*> byId(64, nullptr);
    byId[10] = &muscle;
    byId[16] = &artery;
    const auto dmg = AssessDamage(core.K, r, byId);
    const auto src = FindBleedingSources(BC, r, dmg, byId);
    bool found = false;
    for (const BleedingSource& s : src) {
        if (s.id != 16) continue;
        found = true;
        WB_CHECK(s.vessel && s.limb);
        WB_CHECK(s.rate0 > 0);
        WB_CHECK(s.rate0 <= BC.limbArteryInflowFactor * artery.bloodFlow + 1e-15);
    }
    WB_CHECK(found);
}

WB_TEST(damage, devitalized_mass_grows_with_energy) {
    const Core core;
    const TissueParams muscle = Muscle(10);
    std::vector<const TissueParams*> byId(64, nullptr);
    byId[10] = &muscle;
    double prev = 0;
    for (double v : {250.0, 300.0, 360.0, 420.0}) {
        Options o;
        const Result r =
            core.Penetrate(Fmj9(v), [&](const Vec3&) { return Sample{&muscle, {}}; }, {0, 0, 0}, {1, 0, 0}, o);
        const auto d = AssessDamage(core.K, r, byId);
        WB_CHECK(d.size() == 1);
        if (d.empty()) continue;
        WB_CHECK(d[0].devitalizedMass > prev);
        WB_CHECK(d[0].devitalizedMass >= muscle.rho * d[0].crushVol * (1 - 1e-12));
        prev = d[0].devitalizedMass;
    }
}
