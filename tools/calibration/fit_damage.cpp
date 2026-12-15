// Damage-model calibration and penetration validation in muscle tissue.
// (1) Jussila 2005 Table 7: pig thigh, series with known exit velocity vr and deposited energy Ed.
//     Impact velocity v_i = √(2(Ed + ½ m vr²)/m). The model is run with the same v_i through lw of muscle; vr and Ed are compared.
// (2) Janzon & Seeman 1985: 6 mm steel sphere 0.88 g, ~994 m/s, wound channel 74–98 mm; when the cavity is suppressed with a plaster cast
//     the excised tissue drops 0.31 → 0.19 g/J (39% reduction). The muscle's strain tolerance is fitted to this share.
// Build: cl /std:c++17 /O2 /EHsc /utf-8 fit_damage.cpp
#include "wbsim/BallisticCore.h"
#include <cstdio>
#include <vector>
using namespace wb;

static ProjectileParams Ball(double d, double m, double v) {
    ProjectileParams p; p.d = d; p.L = d; p.m = m; p.v = v; p.nose = ENose::Sphere; p.psi0 = 0; return p;
}

// Impact velocity from a Table 7 row: v_i = √(2(Ed + ½ m vr²)/m)
static double ImpactV(double m, double vr, double Ed) { return std::sqrt(2.0 * (Ed + 0.5 * m * vr * vr) / m); }

int main() {
    Core C;
    TissueParams mus0 = Muscle(10);
    // --- (0) Spitzer-nose Cd and 7.62x39 yaw length: four series, four path lengths (80, 93, 154, 203 mm)
    struct R7 { const char* n; double vr, Ed, lw; } r7[] = {
        {"Tikka tsDpvth", 635.3, 128, 0.080}, {"Tikka S309", 636.0, 139, 0.093},
        {"Berlin Russian", 555.0, 293, 0.154}, {"Albreht FMJ", 514.2, 692, 0.203}};
    double bestE = 1e9, bCd = 0, bLg = 0;
    for (double cd = 0.04; cd <= 0.30; cd += 0.005)
        for (double lg = 0.01; lg <= 0.40; lg += 0.0025) {
            C.K.cdSpitzer = cd; double e = 0;
            for (auto& r : r7) {
                ProjectileParams p = Fmj762x39(); p.nose = ENose::Spitzer; p.yawLen = lg; p.v = ImpactV(p.m, r.vr, r.Ed);
                const Result res = C.PenetrateHomogeneous(p, mus0, r.lw, 5e-4);
                const double q = std::log((res.E0 - res.Eend) / r.Ed); e += q * q;
            }
            if (e < bestE) { bestE = e; bCd = cd; bLg = lg; }
        }
    C.K.cdSpitzer = bCd;
    std::printf("--- (0) Spitzer nose: Cd = %.3f, 7.62x39 Lg = %.1f cm (log-RMS %.2f) ---\n", bCd, bLg * 100, std::sqrt(bestE / 4));
    for (auto& r : r7) {
        ProjectileParams p = Fmj762x39(); p.nose = ENose::Spitzer; p.yawLen = bLg; p.v = ImpactV(p.m, r.vr, r.Ed);
        const Result res = C.PenetrateHomogeneous(p, mus0, r.lw);
        std::printf("  %-16s lw %3.0f mm  Ed data %4.0f  model %4.0f   vr data %4.0f model %4.0f\n", r.n, r.lw * 1000, r.Ed, res.E0 - res.Eend, r.vr, res.vEnd);
    }
    // M193: single series (Berlin, 111 mm, Ed 211 J) → Lg from a single point (no validation)
    double bLg5 = 0, bE5 = 1e9;
    for (double lg = 0.01; lg <= 0.60; lg += 0.0025) {
        ProjectileParams p = M193(); p.nose = ENose::Spitzer; p.frag.enabled = false; p.yawLen = lg; p.v = ImpactV(p.m, 747.9, 211);
        const Result res = C.PenetrateHomogeneous(p, mus0, 0.111, 5e-4);
        const double q = std::fabs(std::log((res.E0 - res.Eend) / 211.0));
        if (q < bE5) { bE5 = q; bLg5 = lg; }
    }
    std::printf("  M193 Lg = %.1f cm (single point, error %.0f%%)\n\n", bLg5 * 100, 100 * (std::exp(bE5) - 1));

    std::printf("--- (1) Penetration in muscle tissue: Jussila 2005 Table 7 ---\n");
    std::printf("%-26s %7s %6s | %8s %8s | %8s %8s\n", "series", "v_i", "lw mm", "vr data", "vr model", "Ed data", "Ed model");
    struct Row { const char* n; ProjectileParams p; double vr, Ed, lw; } rows[] = {
        {"Tikka&Seeman 6 mm sphere", Ball(6e-3, 0.88e-3, 0), 485.5, 400, 0.129},
        {"Berlin M193", M193(), 747.9, 211, 0.111},  // M193 Lg comes from this row (above)
        {"Berlin 7.62x39", Fmj762x39(), 555.0, 293, 0.154},
        {"Albreht 7.62x39", Fmj762x39(), 514.2, 692, 0.203},
        {"Tikka 7.62x39 S309", Fmj762x39(), 636.0, 139, 0.093},
        {"Tikka 7.62x39 tsDpvth", Fmj762x39(), 635.3, 128, 0.080},
    };
    TissueParams mus = Muscle(10);
    for (auto& r : rows) {
        ProjectileParams p = r.p;
        p.v = std::sqrt(2.0 * (r.Ed + 0.5 * p.m * r.vr * r.vr) / p.m);
        if (p.nose != ENose::Sphere) { p.nose = ENose::Spitzer; p.yawLen = (p.d < 6e-3) ? bLg5 : bLg; }
        p.frag.enabled = false; // to compare Ed without mass loss (fragmentation is discussed separately)
        const Result res = C.PenetrateHomogeneous(p, mus, r.lw);
        std::printf("%-26s %7.0f %6.0f | %8.0f %8.0f | %8.0f %8.0f\n", r.n, p.v, r.lw * 1000, r.vr, res.vEnd, r.Ed, res.E0 - res.Eend);
    }

    std::printf("\n--- (2) Muscle: tolerated radius R0 and tolerance eps, fitted to the two measurements of Janzon & Seeman 1985 ---\n");
    // (a) 6 mm sphere 0.88 g 994 m/s, ~86 mm: cavity share 0.387 (plaster 0.19 / control 0.31 g/J)
    // (b) M16A1 (M193), series 1: channel 111–174 mm, 0.33 g/J. Velocity not given in the paper: 950 m/s ESTIMATE; fragmentation as in the defaults.
    auto run = [&](const ProjectileParams& p, double len, double eps, double r0, double& share, double& gpj) {
        TissueParams m = Muscle(10); m.failStrain = eps; m.cavTolRadius = r0;
        Options o; o.maxLen = len; o.maxTissueId = 16;
        const Result r = C.Penetrate(p, [&m](const Vec3&) { return Sample{&m, {}}; }, {0,0,0}, {1,0,0}, o);
        std::vector<const TissueParams*> tb(16, nullptr); tb[10] = &m;
        const auto dmg = AssessDamage(C.K, r, tb);
        if (dmg.empty()) { share = 0.0; gpj = 0.0; return; }  // muscle not reached (cannot happen with a 1-tissue target)
        const OrganDamage& d = dmg.front();
        share = m.rho * d.stretchVol / d.devitalizedMass; gpj = d.devitalizedMass * 1e3 / d.energy;
    };
    const ProjectileParams ball = Ball(6e-3, 0.88e-3, 994);
    ProjectileParams m16 = M193(); m16.v = 950;
    double best = 1e9, bE = 0, bR = 0;
    for (double r0 = 0.0; r0 <= 0.10001; r0 += 0.0025)
        for (double le = std::log(0.05); le <= std::log(20.0); le += 0.05) {
            const double eps = std::exp(le); double sh, gj, sh2, gj2;
            run(ball, 0.086, eps, r0, sh, gj);
            run(m16, 0.142, eps, r0, sh2, gj2);
            const double e = (sh - 0.387) * (sh - 0.387) / (0.05 * 0.05) + std::pow(std::log(gj2 / 0.33), 2) / (0.15 * 0.15);
            if (e < best) { best = e; bE = eps; bR = r0; }
        }
    double sh, gj, sh2, gj2, sh3, gj3, sh4, gj4;
    run(ball, 0.086, bE, bR, sh, gj); run(m16, 0.142, bE, bR, sh2, gj2); run(Fmj9(), 0.20, bE, bR, sh3, gj3);
    ProjectileParams ak = Fmj762x39(); ak.v = 662; run(ak, 0.203, bE, bR, sh4, gj4);
    std::printf("R0 = %.1f cm, eps = %.2f\n", bR * 100, bE);
    std::printf("  sphere: cavity share %.3f (0.387), %.2f g/J (control 0.31)\n", sh, gj);
    std::printf("  M16A1: %.2f g/J (0.33), cavity share %.3f\n", gj2, sh2);
    std::printf("  9 mm FMJ 20 cm muscle: cavity share %.3f (Fackler: small), %.2f g/J  [VALIDATION]\n", sh3, gj3);
    std::printf("  7.62x39 203 mm: %.2f g/J (Jussila series 0.22 / 0.78)  [VALIDATION, wide range]\n", gj4);
    return 0;
}
