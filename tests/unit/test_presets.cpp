// SPDX-License-Identifier: MIT
// Sanity of the tissue and projectile presets: physical ranges and internal consistency, not calibration
// (calibration is checked against published data by tests/validate.cpp).
#include <wbsim/BallisticCore.h>

#include <cstring>
#include <set>
#include <string>

#include "harness.h"

using namespace wb;

namespace {
std::vector<TissueParams> AllTissues() {
    return {Gelatin10(),     SkullVault(),     ThinBone(),  Skin(),          Muscle(),     Liver(),
            Spleen(),        Kidney(),         Heart(),     FemoralArtery(), Aorta(),      VenaCava(),
            CarotidArtery(), CancellousBone(), Cartilage(), HollowViscus(),  FluidOrgan(), SolidOrgan(),
            Fat(),           Airway(),         Artery(),    Vein(),          Lung(),       Brain()};
}
}  // namespace

WB_TEST(tissue, physical_ranges) {
    for (const TissueParams& t : AllTissues()) {
        const bool air = std::strcmp(t.name, "airway") == 0;
        const bool lung = std::strcmp(t.name, "lung") == 0;
        if (air) {
            WB_CHECK(t.rho > 0.5 && t.rho < 2.0);
            WB_CHECK(t.sigma == 0.0);
        } else if (lung) {
            WB_CHECK(t.rho > 200 && t.rho < 700);
        } else {
            WB_CHECK(t.rho >= 900 && t.rho <= 2000);  // fat ~920 up to bone ~1800 kg/m^3
            WB_CHECK(t.sigma > 0.0 && t.sigma < 1e8);
        }
        WB_CHECK(t.failStrain >= 0.0);
        WB_CHECK(t.cavTolRadius >= 0.0);
        WB_CHECK(t.organMass >= 0.0 && t.organMass < 5.0);
        WB_CHECK(t.bloodFlow >= 0.0 && t.bloodFlow <= 5.0e-3 / 60.0 + 1e-12);  // at most cardiac output
        WB_CHECK(t.entryEnergyDensity >= 0.0);
        WB_CHECK(t.name && std::strlen(t.name) > 0);
    }
}

WB_TEST(tissue, default_ids_are_unique) {
    std::set<int> ids;
    for (const TissueParams& t : AllTissues()) {
        WB_CHECK(ids.insert(t.id).second);
    }
}

WB_TEST(tissue, names_are_unique_lowercase_ascii) {
    std::set<std::string> names;
    for (const TissueParams& t : AllTissues()) {
        WB_CHECK(names.insert(t.name).second);
        for (const char* c = t.name; *c; ++c)
            WB_CHECK((*c >= 'a' && *c <= 'z') || *c == '_' || (*c >= '0' && *c <= '9'));
    }
}

WB_TEST(tissue, bone_and_vessel_flags_are_consistent) {
    for (const TissueParams& t : AllTissues()) {
        if (t.bone) WB_CHECK(t.entryEnergyDensity > 0.0);  // bone needs a fracture-initiation energy
        if (t.lumenDiameter > 0.0) {
            WB_CHECK((t.tags & (TagMajorArtery | TagMajorVein)) != 0);
            WB_CHECK(t.lumenDiameter < 0.04);
            WB_CHECK(t.bloodFlow > 0.0);
        }
        if (t.aast != 0) WB_CHECK(t.organMass > 0.0);  // AAST grades need "% of parenchyma"
    }
    WB_CHECK(SkullVault().bone && ThinBone().bone);
    WB_CHECK(SkullVault().bevels && !ThinBone().bevels);
    WB_CHECK((FemoralArtery().tags & TagLimb) != 0);
    WB_CHECK((Aorta().tags & TagLimb) == 0);
}

WB_TEST(tissue, preset_id_argument_is_respected) {
    WB_CHECK(Muscle(42).id == 42);
    WB_CHECK(SkullVault(7).id == 7);
    WB_CHECK(ThinBone(9).id == 9);
}

WB_TEST(projectile, unit_conversions) {
    WB_CHECK_NEAR(Grain(1.0), 64.79891e-6, 1e-15);
    WB_CHECK_NEAR(Grain(124), 8.0351e-3, 1e-7);
    WB_CHECK_NEAR(Inch(1.0), 0.0254, 0.0);
}

WB_TEST(projectile, presets_are_physical) {
    const ProjectileParams all[] = {SteelBB(180), Lrn38(), Fmj9(), Sig357Fn(), Jhp9(), Fmj45(), M193(), Fmj762x39()};
    for (const ProjectileParams& p : all) {
        WB_CHECK(p.d > 4e-3 && p.d < 13e-3);
        WB_CHECK(p.m > 0.3e-3 && p.m < 20e-3);
        WB_CHECK(p.L >= p.d * 0.99);  // a projectile is at least as long as it is wide (sphere: equal)
        WB_CHECK(p.v > 50 && p.v < 1200);
        WB_CHECK(p.psi0 >= 0.0 && p.psi0 < Rad(10.0));
        WB_CHECK(p.yawLen > 0.0);
        // Density of the projectile between lead-free steel and lead: m / (π/4 d² L) bounded by a cylinder.
        const double rhoCyl = p.m / (kPi * 0.25 * p.d * p.d * p.L);
        WB_CHECK(rhoCyl > 3000 && rhoCyl < 11500);
    }
}

WB_TEST(projectile, steel_bb_mass_matches_sphere) {
    const ProjectileParams bb = SteelBB(150);
    WB_CHECK_REL(bb.m, 7850.0 * kPi / 6.0 * 4.5e-3 * 4.5e-3 * 4.5e-3, 1e-12);
    WB_CHECK(bb.nose == ENose::Sphere);
    WB_CHECK_NEAR(bb.v, 150.0, 0.0);
}

WB_TEST(projectile, expanding_and_fragmenting_presets) {
    const ProjectileParams jhp = Jhp9();
    WB_CHECK(jhp.hasExp && jhp.exp.ratio > 1.0 && std::isinf(jhp.yawLen));
    const ProjectileParams m193 = M193();
    WB_CHECK(m193.frag.enabled && m193.frag.v50 > 0 && m193.frag.massLoss > 0 && m193.frag.massLoss < 1);
    WB_CHECK(!Fmj9().frag.enabled && !Fmj9().hasExp);
}
