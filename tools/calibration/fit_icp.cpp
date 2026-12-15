// Calibration of the intracranial pressure (ICP) model.
// Data (as cited by Karger 1995 I): Watkins 1988, dry human skull + 20% gelatin, transverse shot, 6 mm steel sphere:
//   205 m/s → 75 kPa, 450 m/s → 430 kPa, 806 m/s → 2200 kPa.  Control: 3 mm sphere 459 m/s → 65 kPa.
// Dittmann 1989, Plexiglas head + 20% gelatin, fronto-occipital: .22 LR 2.57 g 346 m/s → 75 kPa; 7.65 mm 4.70 g ~270 m/s → 96 kPa.
// Build: cl /std:c++17 /O2 /EHsc /utf-8 fit_icp.cpp
#include "wbsim/BallisticCore.h"
#include <cstdio>
#include <vector>
using namespace wb;

struct Slab {
    std::vector<std::pair<const TissueParams*, double>> L;
    Sample operator()(const Vec3& p) const {
        if (p.x < 0) return {};
        double x0 = 0;
        for (auto& l : L) { double x1 = x0 + l.second; if (p.x < x1) return {l.first, (p.x - x0 < x1 - p.x) ? Vec3{-1,0,0} : Vec3{1,0,0}}; x0 = x1; }
        return {};
    }
};

static ProjectileParams Sphere(double d, double v) {
    ProjectileParams p; p.d = d; p.L = d; p.m = 7850.0 * kPi / 6.0 * d * d * d; p.v = v; p.nose = ENose::Sphere; p.psi0 = 0; return p;
}

int main() {
    Core C;
    // 20% gelatin σ: Maiden 2014 BB 180 m/s, first 20 mm 147.6 J/m, 30 mm 132.0 J/m. Inverse solution.
    TissueParams g20 = Gelatin10(); g20.id = 5; g20.rho = 1060;
    {
        double lo = 1e5, hi = 5e7;
        for (int i = 0; i < 60; ++i) {
            g20.sigma = std::sqrt(lo * hi);
            const double j = (C.EnergyIn(SteelBB(180), 0.025, g20)) / 0.025;
            (j > 140.0 ? hi : lo) = g20.sigma;  // mean of 20 and 30 mm ≈ 140 J/m
        }
        std::printf("20%% gelatin sigma = %.2f MPa (J/m 20 mm: %.1f, 30 mm: %.1f; Maiden 147.6 / 132.0)\n", g20.sigma / 1e6,
                    C.EnergyIn(SteelBB(180), 0.02, g20) / 0.02, C.EnergyIn(SteelBB(180), 0.03, g20) / 0.03);
    }
    const TissueParams skull = SkullVault(1);
    const double chordT = 0.14, chordFO = 0.18; // transverse ~14 cm, fronto-occipital ~18 cm (geometry ESTIMATE)

    struct Case { const char* n; ProjectileParams p; double chord; bool bone; double pk; bool fit; };
    ProjectileParams lr22; lr22.d = 5.7e-3; lr22.m = 2.57e-3; lr22.L = 11e-3; lr22.v = 346; lr22.yawLen = kYawPistolRound;
    ProjectileParams b765; b765.d = 7.85e-3; b765.m = 4.70e-3; b765.L = 12e-3; b765.v = 270; b765.yawLen = kYawPistolRound;
    std::vector<Case> cs = {
        {"Watkins 6 mm 205", Sphere(6e-3, 205), chordT, true, 75, true},
        {"Watkins 6 mm 450", Sphere(6e-3, 450), chordT, true, 430, true},
        {"Watkins 6 mm 806", Sphere(6e-3, 806), chordT, true, 2200, true},
        {"Watkins 3 mm 459", Sphere(3e-3, 459), chordT, true, 65, false},
        {"Dittmann .22 LR 346", lr22, chordFO, false, 75, false},
        {"Dittmann 7.65 270", b765, chordFO, false, 96, false},
    };
    std::vector<double> Eb(cs.size()), Fm(cs.size());
    for (size_t i = 0; i < cs.size(); ++i) {
        Slab s;
        if (cs[i].bone) s.L = {{&skull, 6e-3}, {&g20, cs[i].chord}, {&skull, 6e-3}};
        else s.L = {{&g20, cs[i].chord}};
        Options o; o.recordEvery = 1;
        const Result r = C.Penetrate(cs[i].p, s, {0,0,0}, {1,0,0}, o);
        Eb[i] = r.energyByTissue[5];
        double fm = 0; for (auto& st : r.steps) if (st.tissueId == 5) fm = std::fmax(fm, st.force);
        Fm[i] = fm;
        std::printf("%-22s E0 %7.1f J  to gelatin %7.1f J  F_max %7.0f N  exited=%d  measured %5.0f kPa\n",
                    cs[i].n, r.E0, Eb[i], Fm[i], (int)r.exited, cs[i].pk);
    }
    // Power law p = a·X^b, least squares in log space (only points with fit=true)
    auto fit = [&](const std::vector<double>& X, const char* name) {
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
        for (size_t i = 0; i < cs.size(); ++i) if (cs[i].fit) {
            const double x = std::log(X[i]), y = std::log(cs[i].pk); sx += x; sy += y; sxx += x * x; sxy += x * y; ++n; }
        const double b = (n * sxy - sx * sy) / (n * sxx - sx * sx), a = std::exp((sy - b * sx) / n);
        std::printf("\nPredictor: %s   p[kPa] = %.4g * X^%.3f\n", name, a, b);
        for (size_t i = 0; i < cs.size(); ++i)
            std::printf("  %-22s model %7.0f kPa  measured %5.0f  (%s)\n", cs[i].n, a * std::pow(X[i], b), cs[i].pk, cs[i].fit ? "CALIBRATED" : "CONTROL");
    };
    fit(Eb, "energy deposited in brain (J)");
    fit(Fm, "peak dE/dx in brain (N)");
    return 0;
}
