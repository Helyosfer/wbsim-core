// SPDX-License-Identifier: MIT
// Input validation (wbsim/input_check.h): every rule, the presets pass cleanly, and a fuzz sweep in which every
// input either is rejected with an error or integrates to finite numbers.
#include <wbsim/BallisticCore.h>

#include <cstdint>
#include <limits>
#include <string>

#include "harness.h"

using namespace wb;

namespace {
bool Has(const std::vector<Issue>& v, const std::string& field, Severity s) {
    for (const Issue& i : v)
        if (i.field == field && i.severity == s) return true;
    return false;
}
const double kNaN = std::numeric_limits<double>::quiet_NaN();
const double kInf = std::numeric_limits<double>::infinity();
}  // namespace

WB_TEST(input, presets_have_no_issues) {
    for (const ProjectileParams& p : {SteelBB(180), Lrn38(), Fmj9(), Sig357Fn(), Jhp9(), Fmj45(), M193(), Fmj762x39()})
        WB_CHECK(CheckProjectile(p).empty());
    for (const TissueParams& t :
         {Gelatin10(),     SkullVault(),     ThinBone(),  Skin(),          Muscle(),     Liver(),
          Spleen(),        Kidney(),         Heart(),     FemoralArtery(), Aorta(),      VenaCava(),
          CarotidArtery(), CancellousBone(), Cartilage(), HollowViscus(),  FluidOrgan(), SolidOrgan(),
          Fat(),           Airway(),         Artery(),    Vein(),          Lung(),       Brain()})
        WB_CHECK(CheckTissue(t).empty());
    WB_CHECK(CheckOptions(Options{}).empty());
    WB_CHECK(CheckConstants(Constants{}).empty());
}

WB_TEST(input, projectile_errors) {
    ProjectileParams p = Fmj9();
    p.m = -1;
    p.d = 0;
    p.L = kNaN;
    p.v = kInf;
    p.psi0 = 4.0;
    p.yawLen = 0;
    const auto v = CheckProjectile(p);
    for (const char* f :
         {"projectile.m", "projectile.d", "projectile.L", "projectile.v", "projectile.psi0", "projectile.yawLen"})
        WB_CHECK(Has(v, f, Severity::Error));
    WB_CHECK(HasErrors(v));
    ProjectileParams e = Jhp9();
    e.exp.ratio = 0.8;
    e.exp.len = 0;
    WB_CHECK(Has(CheckProjectile(e), "projectile.exp.ratio", Severity::Error));
    WB_CHECK(Has(CheckProjectile(e), "projectile.exp.len", Severity::Error));
    ProjectileParams f = M193();
    f.frag.massLoss = 1.0;
    f.frag.width = 0;
    WB_CHECK(Has(CheckProjectile(f), "projectile.frag.massLoss", Severity::Error));
    WB_CHECK(Has(CheckProjectile(f), "projectile.frag.width", Severity::Error));
    ProjectileParams n = Fmj9();
    n.nose = static_cast<ENose>(17);  // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange): deliberately invalid
    WB_CHECK(Has(CheckProjectile(n), "projectile.nose", Severity::Error));
}

WB_TEST(input, projectile_warnings_are_not_errors) {
    ProjectileParams p = Fmj9();
    p.v = 1500;
    p.psi0 = Rad(20);
    const auto v = CheckProjectile(p);
    WB_CHECK(Has(v, "projectile.v", Severity::Warning));
    WB_CHECK(Has(v, "projectile.psi0", Severity::Warning));
    WB_CHECK(!HasErrors(v));
}

WB_TEST(input, tissue_rules) {
    TissueParams t = Liver();
    t.rho = 0;
    t.sigma = -1;
    t.organMass = 0;  // AAST organ without mass
    t.aast = 7;
    t.name = nullptr;
    const auto v = CheckTissue(t);
    for (const char* f : {"tissue.rho", "tissue.sigma", "tissue.aast", "tissue.organMass", "tissue.name"})
        WB_CHECK(Has(v, f, Severity::Error));
    TissueParams b = SkullVault();
    b.entryEnergyDensity = 0;
    b.id = -3;
    WB_CHECK(Has(CheckTissue(b), "tissue.entryEnergyDensity", Severity::Warning));
    WB_CHECK(Has(CheckTissue(b), "tissue.id", Severity::Warning));
    WB_CHECK(!HasErrors(CheckTissue(b)));
    WB_CHECK(Has(CheckTissue(Muscle(), "organs[2]."), "organs[2].rho", Severity::Error) == false);
}

WB_TEST(input, option_rules) {
    Options o;
    o.dx = 0;
    o.maxLen = -1;
    o.recordEvery = -2;
    o.fragRoll = 1.0;
    o.maxAirGap = 0.1;
    o.airProbe = 0;
    const auto v = CheckOptions(o);
    for (const char* f :
         {"options.dx", "options.maxLen", "options.recordEvery", "options.fragRoll", "options.airProbe"})
        WB_CHECK(Has(v, f, Severity::Error));
    Options big;
    big.dx = 0.5;
    big.maxLen = 0.1;
    WB_CHECK(Has(CheckOptions(big), "options.dx", Severity::Error));
    Options coarse;
    coarse.dx = 5e-3;
    WB_CHECK(Has(CheckOptions(coarse), "options.dx", Severity::Warning) && !HasErrors(CheckOptions(coarse)));
}

WB_TEST(input, constant_rules) {
    Constants K;
    K.cdSide = 0;
    K.exitBevelProb = 1.5;
    K.fragYaw = 0;
    K.fragSmallCount = -1;
    const auto v = CheckConstants(K);
    for (const char* f :
         {"constants.cdSide", "constants.exitBevelProb", "constants.fragYaw", "constants.fragSmallCount"})
        WB_CHECK(Has(v, f, Severity::Error));
}

WB_TEST(input, format_is_readable) {
    const Issue i{Severity::Error, "projectile.m", "must be finite and > 0 kg (mass)", -1};
    WB_CHECK(Format(i) == "error: projectile.m: must be finite and > 0 kg (mass) (got -1)");
    const Issue w{Severity::Warning, "dir", "direction must be a finite, non-zero vector", kNaN};
    WB_CHECK(Format(w) == "warning: dir: direction must be a finite, non-zero vector");
}

WB_TEST(input, checked_run_refuses_bad_input) {
    const Core core;
    const TissueParams gel = Gelatin10();
    const TissueSampler s = [&gel](const Vec3&) { return Sample{&gel, {}}; };
    const CheckedResult good = PenetrateChecked(core, Fmj9(), s, {0, 0, 0}, {1, 0, 0});
    WB_CHECK(good.ok && good.issues.empty() && good.result.depth > 0.2);
    ProjectileParams bad = Fmj9();
    bad.m = 0;
    const CheckedResult r = PenetrateChecked(core, bad, s, {0, 0, 0}, {1, 0, 0});
    WB_CHECK(!r.ok && HasErrors(r.issues) && r.result.depth == 0.0);
    WB_CHECK(!PenetrateChecked(core, Fmj9(), s, {0, 0, 0}, {0, 0, 0}).ok);
    WB_CHECK(!PenetrateChecked(core, Fmj9(), TissueSampler{}, {0, 0, 0}, {1, 0, 0}).ok);
    WB_CHECK(!PenetrateChecked(core, Fmj9(), s, {kNaN, 0, 0}, {1, 0, 0}).ok);
}

WB_TEST(input, fuzz_either_rejected_or_finite) {
    // Random parameters, deliberately including zero, negative, huge, NaN and infinite values.
    uint64_t st = 0x5eed;
    auto u = [&st]() {
        st ^= st << 13;
        st ^= st >> 7;
        st ^= st << 17;
        return static_cast<double>(st >> 11) * (1.0 / 9007199254740992.0);
    };
    auto wild = [&](double lo, double hi) {
        const double r = u();
        if (r < 0.04) return 0.0;
        if (r < 0.08) return -(lo + (hi - lo) * u());
        if (r < 0.10) return kNaN;
        if (r < 0.12) return kInf;
        if (r < 0.14) return hi * 1e6;
        return lo + (hi - lo) * u();
    };
    const Core core;
    int accepted = 0, rejected = 0;
    for (int i = 0; i < 3000; ++i) {
        ProjectileParams p;
        p.d = wild(2e-3, 15e-3);
        p.m = wild(0.2e-3, 30e-3);
        p.L = wild(2e-3, 40e-3);
        p.v = wild(1, 1500);
        p.psi0 = wild(0, 1.0);
        p.yawLen = u() < 0.3 ? kNoYaw : wild(0.01, 0.3);
        TissueParams t = Gelatin10();
        t.rho = wild(1, 2500);
        t.sigma = wild(0, 1e8);
        Options o;
        o.dx = wild(1e-4, 2e-3);
        o.maxLen = 0.6;
        auto issues = CheckTissue(t);
        const TissueSampler s = [&t](const Vec3&) { return Sample{&t, {}}; };
        if (HasErrors(issues)) {
            ++rejected;
            continue;
        }
        const CheckedResult r = PenetrateChecked(core, p, s, {0, 0, 0}, {1, 0, 0}, o);
        if (!r.ok) {
            ++rejected;
            WB_CHECK(HasErrors(r.issues));
            continue;
        }
        ++accepted;
        const Result& x = r.result;
        WB_CHECK(std::isfinite(x.depth) && std::isfinite(x.Eend) && std::isfinite(x.vEnd) && std::isfinite(x.maxCavD) &&
                 std::isfinite(x.theta) && std::isfinite(x.endPos.x));
        WB_CHECK(x.depth <= o.maxLen + o.dx);
    }
    WB_CHECK(accepted > 500 && rejected > 500);  // the sweep exercises both paths
}
