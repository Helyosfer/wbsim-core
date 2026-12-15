// Calibration and validation checks. If any constant changes, these should turn red.
// Build (MSVC):  cl /std:c++17 /O2 /EHsc /utf-8 /I include validate.cpp
// Build (g++/clang): g++ -std=c++17 -O2 -I include validate.cpp -o validate
#ifdef WBSIM_SINGLE_HEADER
#include "wbsim/wbsim.h"  // single_include/ distribution (tools/amalgamate.py)
#else
#include "wbsim/BallisticCore.h"
#endif
#include <algorithm>
#include <cstdio>

using namespace wb;
static int gFail = 0;

static void Check(const char* name, double got, double lo, double hi, const char* unit, const char* tag) {
    const bool ok = got >= lo && got <= hi;
    if (!ok) ++gFail;
    std::printf("[%s] %-46s %8.2f %-4s  target [%g, %g]  (%s)\n", ok ? "PASS" : "FAIL", name, got, unit, lo, hi, tag);
}

static void Info(const char* name, double got, const char* unit, const char* note) {
    std::printf("[INFO] %-46s %8.2f %-4s  %s\n", name, got, unit, note);
}

// Layered plate phantom: layers are stacked along the normal N; the entry point is on the u=0 surface.
struct Layer { const TissueParams* t; double thick; };
struct Phantom {
    std::vector<Layer> layers; Vec3 N{1, 0, 0};
    Sample operator()(const Vec3& p) const {
        const double u = p.Dot(N);
        if (u < 0) return {};
        double x0 = 0;
        for (const auto& L : layers) {
            const double x1 = x0 + L.thick;
            if (u < x1) return {L.t, (u - x0 < x1 - u) ? N * -1.0 : N}; // outward normal of the nearest surface
            x0 = x1;
        }
        return {};
    }
};

static ProjectileParams Lead9Rn() { // DiMaio experiment: 9 mm, 125 gr lead round nose, short range
    ProjectileParams p; p.d = 9.02e-3; p.m = Grain(125); p.L = 15e-3; p.yawLen = kNoYaw; p.psi0 = 0; return p;
}
static ProjectileParams Lr22() { // .22 LR 40 gr lead RN (yaw length same as pistol RN, ESTIMATE)
    ProjectileParams p; p.d = 5.7e-3; p.m = Grain(40); p.L = 11e-3; p.v = 330; p.yawLen = kYawPistolRound; return p;
}

static double PlateThreshold(const Core& C, ProjectileParams b, const TissueParams& bone, double t) {
    Phantom ph; ph.layers = {{&bone, t}};
    double lo = 1, hi = 1000;
    for (int i = 0; i < 40; ++i) {
        b.v = 0.5 * (lo + hi);
        const Result r = C.Penetrate(b, ph, {0, 0, 0}, {1, 0, 0});
        const bool perf = !r.boneEvents.empty() && r.boneEvents[0].kind == EBoneEvent::Perforation;
        (perf ? hi : lo) = b.v;
    }
    return hi;
}

static void BoneTests(const Core& C) {
    const TissueParams skull = SkullVault(), skin = Skin(), brain = Brain();
    std::printf("--- Bone plate: calibration (DiMaio 2015, fresh human skull, 9 mm 125 gr lead RN) ---\n");
    Check("5 mm vault perforation (DiMaio 290-300 ft/s)", PlateThreshold(C, Lead9Rn(), skull, 5e-3), 85.0, 95.0, "m/s", "CALIBRATED");
    Check("8 mm vault perforation (DiMaio ~350 ft/s)", PlateThreshold(C, Lead9Rn(), skull, 8e-3), 101.0, 113.0, "m/s", "CALIBRATED");
    Info("10 mm vault perforation threshold", PlateThreshold(C, Lead9Rn(), skull, 10e-3), "m/s",
         "DiMaio: no perforation up to 140 m/s (3 shots) -> model DOES NOT MATCH, open issue");
    Info("Bone entry energy density e0", skull.entryEnergyDensity * 1e-6, "J/mm2", "Kneubuehl: 0.19-0.22 (independent, same order of magnitude)");

    std::printf("--- Skin ---\n");
    {
        ProjectileParams p = Lrn38(); p.m = Grain(113); p.yawLen = kNoYaw; p.psi0 = 0;
        Phantom ph; ph.layers = {{&skin, 2e-3}, {&brain, 0.05}};
        p.v = 62; const bool pass62 = C.Penetrate(p, ph, {0,0,0}, {1,0,0}).depth > 2.5e-3;
        p.v = 54; const bool pass54 = C.Penetrate(p, ph, {0,0,0}, {1,0,0}).depth > 2.5e-3;
        Check(".38 113 gr perforates skin at 62 m/s, not at 54", (pass62 && !pass54) ? 1.0 : 0.0, 1.0, 1.0, "", "CALIBRATED (DiMaio >= 58 m/s)");
    }

    std::printf("--- Bone plate: validation ---\n");
    {
        // A rifle bullet loses little speed in the femur: Kneubuehl 1994 (as cited by Jussila 2005), ~30 m/s at 800 m/s.
        ProjectileParams p; p.d = 7.82e-3; p.m = 9.5e-3; p.L = 28e-3; p.v = 800; p.yawLen = kNoYaw; p.psi0 = 0;
        TissueParams marrow = Gelatin10(); marrow.id = 9;
        Phantom ph; ph.layers = {{&skull, 6e-3}, {&marrow, 15e-3}, {&skull, 6e-3}};
        const Result r = C.Penetrate(p, ph, {0,0,0}, {1,0,0});
        Check("7.62 mm 800 m/s femur (2x6 mm cortex) v loss", 800.0 - r.vEnd, 10.0, 60.0, "m/s", "VALIDATION (qualitative, ~30 m/s; geometry ESTIMATE)");
    }
    {
        // Head phantom: 4 mm skin + 6 mm vault + 150 mm brain + 6 mm vault + 4 mm skin (geometry ESTIMATE)
        // Quatrehomme & İşcan 1998: exit/entry outer area ratio 1.14–5.76; exit larger in 16 of 17 pairs; > 2 in 8/17.
        Phantom ph; ph.layers = {{&skin, 4e-3}, {&skull, 6e-3}, {&brain, 0.15}, {&skull, 6e-3}, {&skin, 4e-3}};
        struct Case { const char* n; ProjectileParams p; } cases[] = {{".22 LR", Lr22()}, {"9 mm FMJ", Fmj9()}, {".38 LRN", Lrn38()}};
        for (const auto& cs : cases) {
            uint64_t st = 12345;
            auto rnd = [&st]() { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return static_cast<double>(st >> 11) * (1.0 / 9007199254740992.0); };
            std::vector<double> ratios; int perf2 = 0, larger = 0, doubled = 0; const int N = 300;
            for (int i = 0; i < N; ++i) {
                ProjectileParams p = cs.p; p.psi0 = Rad(1.0 + 2.0 * rnd());
                Options o; o.rng = rnd; o.yawAzimuth = 2.0 * kPi * rnd(); o.fragRoll = rnd();
                const Result r = C.Penetrate(p, ph, {0,0,0}, {1,0,0}, o);
                if (r.boneEvents.size() >= 2 && r.boneEvents[1].kind == EBoneEvent::Perforation) {
                    ++perf2;
                    const double en = r.boneEvents[0].arrivalD, ex = r.boneEvents[1].departureD; // outer surfaces
                    const double q = (ex * ex) / (en * en);
                    ratios.push_back(q); if (q > 1.0) ++larger; if (q > 2.0) ++doubled;
                }
            }
            std::sort(ratios.begin(), ratios.end());
            char n[96];
            std::snprintf(n, sizeof n, "%s head: share of shots that exit", cs.n); Info(n, 100.0 * perf2 / N, "%", "");
            if (ratios.empty()) continue;
            const double med = ratios[ratios.size() / 2];
            std::snprintf(n, sizeof n, "%s head: exit/entry area ratio median", cs.n);
            Check(n, med, 1.14, 5.76, "x", "VALIDATION (Quatrehomme 1998 range)");
            std::snprintf(n, sizeof n, "%s head: share with exit > entry", cs.n);
            Check(n, 100.0 * larger / static_cast<double>(ratios.size()), 80.0, 100.0, "%", "VALIDATION (16/17 = 94%)");
            std::snprintf(n, sizeof n, "%s head: share with ratio > 2", cs.n);
            Info(n, 100.0 * doubled / static_cast<double>(ratios.size()), "%", "Quatrehomme: 8/17 = 47%");
        }
    }
    {
        // Ricochet angle: 9 mm FMJ 360 m/s, 6 mm vault (no source, info only)
        double crit = -1;
        for (double deg = 60; deg < 90; deg += 0.25) {
            Phantom ph; ph.layers = {{&skull, 6e-3}, {&brain, 0.1}};
            const Vec3 dir{std::cos(Rad(deg)), std::sin(Rad(deg)), 0};
            const Result r = C.Penetrate(Fmj9(), ph, {0,0,0}, dir);
            if (!r.boneEvents.empty() && r.boneEvents[0].kind == EBoneEvent::Ricochet) { crit = deg; break; }
        }
        Info("9 mm FMJ 360 m/s ricochet onset angle (from normal)", crit, "deg", "no source; criterion ESTIMATE");
    }
}

static ProjectileParams SteelSphere(double d, double v) {
    ProjectileParams p; p.d = d; p.L = d; p.m = 7850.0 * kPi / 6.0 * d * d * d; p.v = v; p.nose = ENose::Sphere; p.psi0 = 0; return p;
}

static void IcpTests(const Core& C) {
    const TissueParams skull = SkullVault(1), skin = Skin(3), brain = Brain(4);
    TissueParams g20 = Gelatin10(); g20.id = 5; g20.rho = 1060; g20.sigma = 5.79e6; // 20% gelatin, inverse solution from Maiden 2014
    auto run = [&](const ProjectileParams& p, std::vector<Layer> L, int brainId) {
        Phantom ph; ph.layers = std::move(L);
        const Result r = C.Penetrate(p, ph, {0,0,0}, {1,0,0});
        return Intracranial(C.K, r, {brainId}, p.m);
    };
    std::printf("--- Closed skull: calibration ---\n");
    // Watkins 1988: dry human skull + 20% gelatin, transverse (~14 cm), centre pressure
    const double wv[3] = {205, 450, 806}, wp[3] = {75, 430, 2200};
    for (int i = 0; i < 3; ++i) {
        char n[80]; std::snprintf(n, sizeof n, "Watkins 6 mm %g m/s path pressure (%g kPa)", wv[i], wp[i]);
        const auto I = run(SteelSphere(6e-3, wv[i]), {{&skull, 6e-3}, {&g20, 0.14}, {&skull, 6e-3}}, 5);
        Check(n, I.pNear / 1e3, wp[i] * 0.7, wp[i] * 1.3, "kPa", "CALIBRATED");
    }
    // Dittmann 1989: Plexiglas head + 20% gelatin, fronto-occipital (~18 cm), pressure under the skull
    {
        ProjectileParams lr; lr.d = 5.7e-3; lr.m = 2.57e-3; lr.L = 11e-3; lr.v = 346; lr.yawLen = kYawPistolRound;
        ProjectileParams b7; b7.d = 7.85e-3; b7.m = 4.70e-3; b7.L = 12e-3; b7.v = 270; b7.yawLen = kYawPistolRound;
        Check("Dittmann .22 LR wall pressure (75 kPa)", run(lr, {{&g20, 0.18}}, 5).pWall / 1e3, 75 * 0.85, 75 * 1.15, "kPa", "CALIBRATED");
        Check("Dittmann 7.65 mm wall pressure (96 kPa)", run(b7, {{&g20, 0.18}}, 5).pWall / 1e3, 96 * 0.85, 96 * 1.15, "kPa", "CALIBRATED");
    }
    std::printf("--- Closed skull: validation ---\n");
    Check("Watkins 3 mm 459 m/s path pressure (65 kPa)", run(SteelSphere(3e-3, 459), {{&skull, 6e-3}, {&g20, 0.14}, {&skull, 6e-3}}, 5).pNear / 1e3,
          65 * 0.6, 65 * 1.4, "kPa", "VALIDATION");
    {
        // Lazarjan 2015: 9 mm FMJ 7.45 g, sheep head; minimum pressure needed for brain expulsion 712 kPa (cattle 468)
        ProjectileParams p = Fmj9(360); p.m = 7.45e-3; // velocity not given in the paper: 360 m/s ESTIMATE
        const auto I = run(p, {{&skin, 4e-3}, {&skull, 6e-3}, {&brain, 0.07}, {&skull, 6e-3}, {&skin, 4e-3}}, 4);
        Check("Lazarjan sheep: 9 mm path pressure >= 468 kPa", I.pNear / 1e3, 468, 5000, "kPa", "VALIDATION (lower bound)");
    }
    {
        // Zhang 2005: 9 mm 378 m/s, 20 cm Sylgard block, sensors away from the path; peak 228–243 kPa. Different material: order-of-magnitude check.
        const auto I = run(Fmj9(378), {{&brain, 0.20}}, 4);
        Check("Zhang 9 mm wall pressure, within 2x (243 kPa)", I.pWall / 1e3, 243 / 2.0, 243 * 2.0, "kPa", "VALIDATION (order of magnitude)");
    }
    {
        // Butler 1945 (as cited by Karger): minimal skull damage in a head with the brain removed
        TissueParams air = Gelatin10(); air.rho = 1.2; air.sigma = 0; air.id = 6;
        const auto I = run(Fmj9(), {{&skull, 6e-3}, {&air, 0.15}, {&skull, 6e-3}}, 4);
        Check("Empty skull: indirect fracture probability", I.probIndirect, 0.0, 0.01, "", "VALIDATION (qualitative, Butler 1945)");
    }
    std::printf("--- Head phantom: fracture summary (4 mm skin, 6 mm vault, 15 cm brain) ---\n");
    std::printf("%-20s %8s %9s %9s %8s %8s %6s %6s %9s\n", "bullet", "E_brain", "p_wall", "p_path", "P(indir)", "P(expl)", "rad.in", "rad.ex", "conc.gen");
    struct Rw { const char* n; ProjectileParams p; } rows[] = {
        {".22 LR", Lr22()}, {"9 mm FMJ", Fmj9()}, {"9 mm JHP", Jhp9()}, {".38 LRN", Lrn38()}, {".45 ACP FMJ", Fmj45()},
        {"5.56 M193", M193()}, {"7.62x39 FMJ", Fmj762x39()}};
    double pExpRifle = 1, pExpPistol = 0;
    for (const auto& rw : rows) {
        const auto I = run(rw.p, {{&skin, 4e-3}, {&skull, 6e-3}, {&brain, 0.15}, {&skull, 6e-3}, {&skin, 4e-3}}, 4);
        const int rg = I.radials.size() > 0 ? I.radials[0].count : 0, rc = I.radials.size() > 1 ? I.radials[1].count : 0;
        std::printf("%-20s %6.0f J %6.0f kPa %6.0f kPa%s %7.2f %8.2f %6d %6d %9d\n", rw.n, I.energyBrain, I.pWall / 1e3, I.pNear / 1e3,
                    I.pNearExtrapolated ? "*" : " ", I.probIndirect, I.probExplosive, rg, rc, I.concentricGenerations);
        if (rw.p.d < 6e-3 && rw.p.v > 600) pExpRifle = I.probExplosive;            // 5.56
        else if (rw.p.v < 600) pExpPistol = std::fmax(pExpPistol, I.probExplosive);
    }
    std::printf("  * path pressure outside the calibration range (dE/dx > 2266 N), indicative only\n");
    Check("5.56: explosive fracture probability", pExpRifle, 0.8, 1.0, "", "CONSISTENCY (2022 synthetic head; threshold ESTIMATE)");
    std::printf("  Note: after calibration to muscle data, 7.62x39 leaves ~330 J in the brain; explosive fracture probability is low.\n"
                "        This contradicts the 2022 synthetic skull finding (docs/MODEL.md §14).\n");
    Check("Pistol: explosive fracture probability (max)", pExpPistol, 0.0, 0.3, "", "CONSISTENCY (threshold ESTIMATE)");
    {
        // Watkins 1988 preliminary series (dry skull + 20% gelatin, qualitative; [KA31] p. S41): a shot leaving ~250 J caused "marked
        // damage", ~440 J "very severe fragmentation". Energy is skull + gelatin combined; the model pressure is an upper estimate here.
        auto pExp = [&](double E) { return Logistic(std::log(C.K.icpWallPerJ * E / C.K.pExplosive50) / C.K.pLogWidth); };
        Check("Watkins ~250 J: explosive fracture prob. < 0.5", pExp(250.0), 0.0, 0.5, "", "CONSISTENCY (qualitative) [KA31]");
        Check("Watkins ~440 J: explosive fracture prob. > 0.5", pExp(440.0), 0.5, 1.0, "", "CONSISTENCY (qualitative) [KA31]");
    }
}

static void DamageTests(const Core& C) {
    const TissueParams mus = Muscle(10), liv = Liver(11);
    auto Vi = [](double m, double vr, double Ed) { return std::sqrt(2.0 * (Ed + 0.5 * m * vr * vr) / m); };
    std::printf("--- Muscle tissue: Jussila 2005 Table 7 (pig thigh) ---\n");
    struct Rw { const char* n; ProjectileParams p; double vr, Ed, lw; const char* tag; } rows[] = {
        {"7.62x39 tsDpvth 80 mm", Fmj762x39(), 635.3, 128, 0.080, "CALIBRATED"},
        {"7.62x39 S309 93 mm", Fmj762x39(), 636.0, 139, 0.093, "CALIBRATED"},
        {"7.62x39 Berlin 154 mm", Fmj762x39(), 555.0, 293, 0.154, "CALIBRATED"},
        {"7.62x39 Albreht 203 mm", Fmj762x39(), 514.2, 692, 0.203, "CALIBRATED"},
        {"M193 Berlin 111 mm", M193(), 747.9, 211, 0.111, "CALIBRATED (single point)"},
        {"6 mm steel sphere 129 mm", SteelSphere(6e-3, 0), 485.5, 400, 0.129, "VALIDATION (muscle sigma from Maiden 180 m/s)"},
    };
    for (auto& r : rows) {
        ProjectileParams p = r.p; p.m = (p.nose == ENose::Sphere) ? 0.88e-3 : p.m; p.v = Vi(p.m, r.vr, r.Ed); p.frag.enabled = false;
        const Result res = C.PenetrateHomogeneous(p, mus, r.lw);
        char n[80]; std::snprintf(n, sizeof n, "%s: Ed (data %.0f J)", r.n, r.Ed);
        Check(n, res.E0 - res.Eend, r.Ed * 0.75, r.Ed * 1.25, "J", r.tag);
    }
    auto damage = [&](const ProjectileParams& p, const TissueParams& t, double len) {
        Options o; o.maxLen = len; o.maxTissueId = 16;
        const Result r = C.Penetrate(p, [&t](const Vec3&) { return Sample{&t, {}}; }, {0,0,0}, {1,0,0}, o);
        std::vector<const TissueParams*> tb(16, nullptr); tb[t.id] = &t;
        return AssessDamage(C.K, r, tb)[0];
    };
    std::printf("--- Devitalized tissue ---\n");
    {
        ProjectileParams b = SteelSphere(6e-3, 994); b.m = 0.88e-3;
        const auto d = damage(b, mus, 0.086);
        Check("Janzon sphere: dead tissue/E (ctrl 0.31 g/J)", d.devitalizedMass * 1e3 / d.energy, 0.24, 0.40, "g/J", "VALIDATION (partially overlapping data)");
        Check("Janzon sphere: cavity share (0.387)", mus.rho * d.stretchVol / d.devitalizedMass, 0.35, 0.42, "", "CALIBRATED");
    }
    {
        const auto dm = damage(Fmj9(), mus, 0.20), dl = damage(Fmj9(), liv, 0.20);
        const double sm = mus.rho * dm.stretchVol / dm.devitalizedMass, sl = liv.rho * dl.stretchVol / dl.devitalizedMass;
        Info("9 mm FMJ cavity share in muscle", sm, "", "Fackler/Hollerman call it 'negligible'; Janzon calibration gives ~0.29 (open issue)");
        Check("9 mm FMJ cavity share: liver > muscle", sl / std::fmax(sm, 1e-6), 1.2, 1e9, "x", "CONSISTENCY (Hollerman ordering; factor ESTIMATE)");
        Info("9 mm FMJ 20 cm: dead tissue, muscle", dm.devitalizedMass * 1e3, "g", "");
        Info("9 mm FMJ 20 cm: dead tissue, liver", dl.devitalizedMass * 1e3, "g", "");
        ProjectileParams ak = Fmj762x39(); ak.v = 662;
        const auto dr = damage(ak, mus, 0.203);
        Check("7.62x39 662 m/s 203 mm muscle: dead tissue/E", dr.devitalizedMass * 1e3 / dr.energy, 0.12, 0.78, "g/J",
              "VALIDATION (Jussila Table 7 series range; Albreht 0.22, Berlin 0.78)");
    }
    std::printf("--- AAST 2018 (liver) ---\n");
    {
        Check("9 mm FMJ 10 cm path in liver: grade", damage(Fmj9(), liv, 0.10).aastGrade, 3, 3, "", "AAST: >3 cm depth = III");
        // Grazing the edge: only a 1.2 cm path in the liver -> small laceration depth
        Phantom ph; TissueParams m2 = mus; ph.layers = {{&liv, 0.012}, {&m2, 0.05}};
        Options o; o.maxTissueId = 16;
        const Result r = C.Penetrate(Fmj9(), ph, {0,0,0}, {1,0,0}, o);
        std::vector<const TissueParams*> tb(16, nullptr); tb[11] = &liv; tb[10] = &m2;
        int g = 0; for (auto& d : AssessDamage(C.K, r, tb)) if (d.id == 11) g = d.aastGrade;
        Check("9 mm FMJ 1.2 cm path at liver edge: grade", g, 1, 2, "", "AAST: <1 cm I, 1-3 cm II");
    }
    std::printf("--- Head trajectory class (Gressot 2014) ---\n");
    {
        TissueParams sk = SkullVault(1), hl = Brain(4), hr = Brain(5), fl = Brain(6), fr = Brain(7), pf = Brain(8), vn = Brain(9);
        hl.tags = TagHemiL; hr.tags = TagHemiR; fl.tags = TagHemiL | TagFrontal; fr.tags = TagHemiR | TagFrontal;
        pf.tags = TagPosteriorFossa; vn.tags = TagHemiL | TagVentricle;
        std::vector<const TissueParams*> tb(16, nullptr);
        for (auto* t : {&sk, &hl, &hr, &fl, &fr, &pf, &vn}) tb[t->id] = t;
        auto cls = [&](std::vector<Layer> L, const PatientVars& pv = {}) {
            Phantom ph; ph.layers = std::move(L); Options o; o.maxTissueId = 16;
            return ClassifyHead(C.Penetrate(Fmj9(), ph, {0,0,0}, {1,0,0}, o), tb, pv);
        };
        const auto bi = cls({{&sk, 6e-3}, {&hl, 0.07}, {&hr, 0.07}, {&sk, 6e-3}});
        Check("Left+right hemisphere: bihemispheric mortality", bi.mortalityGressot, 0.676, 0.676, "", "Gressot Table 3");
        const auto bf = cls({{&sk, 6e-3}, {&fl, 0.06}, {&fr, 0.06}, {&sk, 6e-3}});
        Check("Both frontal lobes: bifrontal mortality", bf.mortalityGressot, 0.389, 0.389, "", "Gressot Table 3");
        const auto tv = cls({{&sk, 6e-3}, {&vn, 0.03}, {&hl, 0.05}, {&sk, 6e-3}}, PatientVars{40, 3, 0});
        Check("One hemisphere + ventricle: transventricular", tv.transventricular ? 1.0 : 0.0, 1, 1, "", "");
        Check("Baylor: age 40, GCS 3, no pupils, unihemisph.", tv.baylorScore, 3, 3, "", "Gressot: 3 points ~75%");
        const auto p = cls({{&sk, 8e-3}, {&pf, 0.06}, {&sk, 8e-3}});
        Check("Posterior fossa mortality", p.mortalityGressot, 0.75, 0.75, "", "Gressot Table 3");
    }
}

static void BleedingTests(const Core& C) {
    const BleedingConstants BC;
    const TissueParams mus = Muscle(10), liv = Liver(11), fem = FemoralArtery(16), hrt = Heart(15);
    auto run = [&](std::vector<Layer> L, std::vector<const TissueParams*>& tb) {
        Phantom ph; ph.layers = std::move(L); Options o; o.maxTissueId = 32;
        const Result r = C.Penetrate(Fmj9(), ph, {0,0,0}, {1,0,0}, o);
        return FindBleedingSources(BC, r, AssessDamage(C.K, r, tb), tb);
    };
    std::vector<const TissueParams*> tb(32, nullptr);
    tb[10] = &mus; tb[11] = &liv; tb[15] = &hrt; tb[16] = &fem;
    auto mlmin = [](double r) { return r * 6e7; };

    std::printf("--- Bleeding (MODEL; consistency checks, no real validation data) ---\n");
    // Thigh: muscle 3 cm + femoral artery 0.8 cm + muscle 3 cm
    const auto srcF = run({{&mus, 0.03}, {&fem, 0.008}, {&mus, 0.03}}, tb);
    Check("Femoral artery shot: number of sources", (double)srcF.size(), 1, 1, "", "only vessels produce sources (muscle mass unknown)");
    if (!srcF.empty()) {
        Info("Femoral artery initial bleeding rate", mlmin(srcF[0].rate0), "mL/min", "limited by limb inflow [KB37]; orifice Cd CALIBRATED [KB5]+[KB6]");
        BleedingScenario sc; const auto tl = SimulateBleeding(BC, srcF, sc);
        Info("Femoral, untreated: time to class III (shock)", tl.tShock / 60.0, "min", "");
        Info("Femoral, untreated: time to class IV", tl.tClassIV / 60.0, "min", "");
        Check("Kauvar 2006: untreated artery, class IV < 24 h", tl.tClassIV >= 0 ? tl.tClassIV / 3600.0 : 99.0, 0.0, 24.0, "h", "CONSISTENCY");
        Check("Conservation: sum of sources = total loss", std::fabs(tl.integratedSourceLoss - tl.totalLoss) * 1e6, 0.0, 1e-6, "mL", "CONSISTENCY");
        BleedingScenario early = sc; early.tourniquetTime = 0.5 * tl.tShock;
        BleedingScenario late = sc; late.tourniquetTime = 1.5 * tl.tShock;
        const auto te = SimulateBleeding(BC, srcF, early), tlt = SimulateBleeding(BC, srcF, late);
        Check("Kragh: tourniquet before shock -> no shock", te.shockAtTourniquet ? 1.0 : 0.0, 0, 0, "", "CONSISTENCY (Kragh definition mapping ESTIMATE)");
        Check("Kragh: tourniquet after shock -> shock", tlt.shockAtTourniquet ? 1.0 : 0.0, 1, 1, "", "CONSISTENCY");
        Check("Tourniquet stops limb source (loss frozen)", std::fabs(te.totalLoss - te.lossAtTourniquet) * 1e6, 0.0, 1e-6, "mL", "CONSISTENCY");
        Info("Early tourniquet: total loss", te.totalLoss * 1e6, "mL", "");
    }
    // Liver 10 cm: not a limb, so the tourniquet must have no effect
    const auto srcL = run({{&mus, 0.02}, {&liv, 0.10}, {&mus, 0.02}}, tb);
    Check("Liver shot: number of sources", (double)srcL.size(), 1, 1, "", "");
    if (!srcL.empty()) {
        Info("Liver 10 cm: initial bleeding rate", mlmin(srcL[0].rate0), "mL/min", "ESTIMATE from parameters");
        BleedingScenario sc; const auto a = SimulateBleeding(BC, srcL, sc);
        sc.tourniquetTime = 60; const auto b = SimulateBleeding(BC, srcL, sc);
        Info("Liver: time to class III", a.tShock / 60.0, "min", "");
        Check("Liver: tourniquet has no effect (not a limb)", std::fabs(a.totalLoss - b.totalLoss) * 1e6, 0.0, 1e-6, "mL", "CONSISTENCY");
    }
    // Heart
    const auto srcH = run({{&mus, 0.02}, {&hrt, 0.08}, {&mus, 0.02}}, tb);
    if (!srcH.empty()) {
        BleedingScenario sc; const auto h = SimulateBleeding(BC, srcH, sc);
        Info("Heart 8 cm: initial rate", mlmin(srcH[0].rate0), "mL/min", "ESTIMATE; tamponade not modelled");
        Info("Heart: time to class III", h.tShock / 60.0, "min", "");
    }
    // Muscle only: no source
    const auto srcM = run({{&mus, 0.10}}, tb);
    Check("Muscle only: no source", (double)srcM.size(), 0, 0, "", "muscle mass unknown; no hidden assumption");
    // Head: TBI dominant-cause label
    HeadOutcome h; h.trajectory = EHeadTrajectory::PosteriorFossa;
    Check("Posterior fossa: brain injury dominant cause", TbiDominant(h) ? 1.0 : 0.0, 1, 1, "", "Eastridge 2011 (classification)");
    std::printf("--- Bleeding: literature anchors (docs/REFERENCES.md) ---\n");
    {
        // T1: 6 mm punch hole in the pig femoral artery, 45 s free bleeding. The pig's resting femoral flow is not modelled:
        // orifice branch only (no upper bound). Blood volume 73 mL/kg (pig; [KB15]), MAP 65 mmHg ([KB6] p. 452).
        BleedingConstants pig = BC; pig.bloodVolumePerKg = 73e-6; pig.meanArterialPressure = 65.0 * 133.322;
        const double A6 = kPi * 0.25 * 6e-3 * 6e-3;
        auto loss45 = [&](double massKg) {
            BleedingSource s; s.rate0 = VesselOrificeFlow(pig, A6, pig.meanArterialPressure); s.vessel = true; s.limb = true;
            BleedingScenario sc; sc.bodyMassKg = massKg; sc.horizon = 45.0 - pig.dt; // 45 steps × 1 s = 45 s
            return SimulateBleeding(pig, {s}, sc).totalLoss * 1e6 / massKg; // mL/kg
        };
        Check("T1 pig 6 mm femoral hole 45 s (Kheirabadi 2009)", loss45(37.0), 15.9, 20.6, "mL/kg", "CALIBRATED [KB5]+[KB6]");
        Check("T1 Kumar 2024 6 mm hole 45 s (16.3-17.5, +-1 SD)", loss45(41.5), 15.0, 18.7, "mL/kg", "VALIDATION (weak, n=3) [KB8]");
        Info("T1 Li 2016 6 mm hole 45 s (measured 6.8-8.3)", loss45(37.1), "mL/kg", "DOES NOT MATCH [KB7]: measurement ~2.4x lower; Cd not tuned to it");
    }
    // T2: loss fraction at which circulation stops; in controlled stepwise haemorrhage in pigs, cardiac arrest at 45–65% (median 57%).
    Check("T2 mapZeroAt (Lervik 2021: 45-65%)", BC.mapZeroAt * 100.0, 45.0, 65.0, "%", "CONSISTENCY [KB13] (the parameter itself)");
    {
        // T3: order-of-magnitude band for organ bleeding. Upper end: grade V liver, first 30 s 16–24 mL/kg/min ([KB14], [KB15]).
        const auto srcL2 = run({{&mus, 0.02}, {&liv, 0.10}, {&mus, 0.02}}, tb);
        const double r = srcL2.empty() ? -1.0 : mlmin(srcL2[0].rate0) / 70.0;
        Check("T3 liver 10 cm bleeding rate, pig magnitude", r, 0.0, 24.0, "mL/kg/min", "CONSISTENCY (weak, upper magnitude only)");
    }
    {
        // Upper bounds: a vessel source does not exceed cardiac output; complete femoral transection stays below the 8 × resting-flow bound.
        if (!srcF.empty()) Check("Femoral transection: <= 8 x resting flow", mlmin(srcF[0].rate0), 0.0, 8.0 * 350.0, "mL/min", "CONSISTENCY");
        const TissueParams ao = Aorta(17); tb[17] = &ao;
        const auto srcA = run({{&mus, 0.02}, {&ao, 0.025}, {&mus, 0.02}}, tb);
        if (!srcA.empty()) Check("Aortic transection: <= cardiac output", mlmin(srcA[0].rate0), 0.0, 5000.0, "mL/min", "CONSISTENCY (physical bound)");
        tb[17] = nullptr;
    }
    if (!srcF.empty()) {
        // T4 (design decision): complete transection of a limb artery is limited by limb inflow ([KB37] method).
        // 62 kg complete femoral transection: initial ≤ 1 L/min; shock (30%) at the fast end of the clinical/forensic range, 3–6 min.
        Check("T4 femoral transection: initial rate (inflow)", mlmin(srcF[0].rate0), 0.0, 1000.0, "mL/min", "CONSISTENCY [KB37], [KB38], [KB39]");
        BleedingScenario s62; s62.bodyMassKg = 62.0; const auto t62 = SimulateBleeding(BC, srcF, s62);
        Check("T4 62 kg femoral transection: shock (30%) time", t62.tShock / 60.0, 3.0, 6.0, "min", "CONSISTENCY [KB37] (5.55-22.2 min 40%), [KB11]");
        Info("T4 62 kg femoral transection: class IV (40%) time", t62.tClassIV / 60.0, "min", "[KB37] Case 4 model 5.55-22.2 min, actual 20 min");
    }

}

// Re-entry and multiple targets. No fitting; conservation and continuity checks.
static void ReentryTests(const Core& C) {
    std::printf("--- Re-entry and multiple targets (conservation) ---\n");
    const TissueParams skin = Skin(1), mus = Muscle(2);
    // Arm-like: skin 0.4 + muscle 7 + skin 0.4 cm, 10 cm air, then skin 0.4 + muscle 40 cm
    Phantom ph; ph.layers = {{&skin, 0.004}, {&mus, 0.07}, {&skin, 0.004}, {nullptr, 0.10}, {&skin, 0.004}, {&mus, 0.40}};
    Options o; o.recordEvery = 4;
    const Result r0 = C.Penetrate(Fmj9(), ph, {0,0,0}, {1,0,0}, o);
    Check("Air gap disabled: exits from arm (segments)", (double)r0.segments.size(), 1, 1, "n", "VALIDATION (conservation)");
    Check("Air gap disabled: exit", r0.exited ? 1.0 : 0.0, 1, 1, "-", "VALIDATION (conservation)");
    o.maxAirGap = 0.5;
    const Result r1 = C.Penetrate(Fmj9(), ph, {0,0,0}, {1,0,0}, o);
    Check("Arm -> torso: two segments", (double)r1.segments.size(), 2, 2, "n", "VALIDATION (conservation)");
    if (r1.segments.size() == 2) {
        const Segment& a = r1.segments[0]; const Segment& b = r1.segments[1];
        Check("Speed constant in air (|v2 in - v1 out|)", std::fabs(b.vIn - a.vOut), 0, 1e-9, "m/s", "VALIDATION (ESTIMATE assumption)");
        Check("Second entry point (x)", b.entry.x * 100, 17.75, 17.85, "cm", "VALIDATION (geometry)");
        Check("Arm segment path", (a.sOut - a.sIn) * 100, 7.7, 7.9, "cm", "VALIDATION (geometry)");
        Check("Total path = sum of segment paths", std::fabs(r1.depth - ((a.sOut - a.sIn) + (b.sOut - b.sIn))) * 100, 0, 1e-6, "cm", "VALIDATION (conservation)");
    }
    // Both models agree on the first segment (the air gap does not change where the segment ends)
    Check("First segment exit speed same (gap on/off)", std::fabs(r1.segments[0].vOut - r0.vEnd), 0, 1e-9, "m/s", "VALIDATION (conservation)");
    Check("Skin energy increases (extra skin crossings)", r1.energyByTissue[1] - r0.energyByTissue[1], 1e-6, 1e9, "J", "VALIDATION (qualitative)");

    // Multiple targets: 15 + 15 cm muscle chain (carried state) = single 30 cm muscle, in terms of energy
    {
        Phantom a; a.layers = {{&mus, 0.15}};
        Phantom whole; whole.layers = {{&mus, 0.30}};
        Options oc;
        const Result ra = C.Penetrate(Fmj9(), a, {0,0,0}, {1,0,0}, oc);
        oc.carry = &ra.endState;
        const Result rb = C.Penetrate(Fmj9(), a, {0,0,0}, {1,0,0}, oc);
        const Result rw = C.Penetrate(Fmj9(), whole, {0,0,0}, {1,0,0});
        Check("Chain: E0(2nd body) = Eend(1st body)", std::fabs(rb.E0 - ra.Eend), 0, 1e-9, "J", "VALIDATION (conservation)");
        Check("Chain: yaw carried over (2nd max - 1st final)", Deg(rb.maxYaw) - Deg(ra.endState.psi), 0, 1e9, "deg", "VALIDATION (conservation)");
        Check("Chain 15+15 cm = single 30 cm (Eend diff.)", std::fabs(rb.Eend - rw.Eend) / std::fmax(rw.E0, 1.0) * 100, 0, 0.5, "%E0", "VALIDATION (conservation)");
    }
    // Expansion persists: JHP expands in the 1st target and enters the 2nd already expanded; an unexpanded one stays unexpanded
    {
        Phantom a; a.layers = {{&mus, 0.10}};
        const Result ra = C.Penetrate(Jhp9(), a, {0,0,0}, {1,0,0});
        Options oc; oc.carry = &ra.endState;
        const Result rb = C.Penetrate(Jhp9(), a, {0,0,0}, {1,0,0}, oc);
        Check("JHP: expanded in 1st body", ra.expanded, 1.59, 1.61, "x", "VALIDATION (conservation)");
        Check("JHP: stays expanded in 2nd body", rb.expanded, 1.59, 1.61, "x", "VALIDATION (conservation)");
        ProjectileParams slow = Jhp9(); slow.v = 200;   // below vMin 250: does not expand
        Phantom thin; thin.layers = {{&mus, 0.03}};
        const Result sa = C.Penetrate(slow, thin, {0,0,0}, {1,0,0});
        Options os; os.carry = &sa.endState;
        const Result sb = C.Penetrate(slow, a, {0,0,0}, {1,0,0}, os);
        Check("JHP 200 m/s: no expansion in 2nd body either", sb.expanded, 1.0, 1.0, "x", "VALIDATION (conservation)");
    }
}

int main() {
    Core C;
    const TissueParams gel = Gelatin10();

    std::printf("--- Calibration (fitted data) ---\n");
    // Jussila 2004: l = 0.594 v - 21.92 mm (±5); Fackler 1985: 180 m/s -> 85 ± 5 mm
    for (double v : {120.0, 150.0, 180.0, 210.0, 250.0}) {
        char n[64]; std::snprintf(n, sizeof n, "BB %g m/s depth (Jussila 2004)", v);
        const double ref = 0.594 * v - 21.92;
        Check(n, C.PenetrateHomogeneous(SteelBB(v), gel).depth * 1000, ref - 5, ref + 5, "mm", "CALIBRATED");
    }
    Check(".38 LRN 158 gr depth (Ragsdale/Datoc)", C.PenetrateHomogeneous(Lrn38(), gel).depth * 100, 50.0, 55.0, "cm", "CALIBRATED");
    Check("9 mm FMJ first 15 cm energy (Keys 2015)", C.EnergyIn(Fmj9(), 0.15, gel), 220.0, 246.0, "J", "CALIBRATED");
    Check("9 mm FMJ peak cavity diameter (Keys 2015)", C.PenetrateHomogeneous(Fmj9(), gel).maxCavD * 100, 9.0, 11.0, "cm", "CALIBRATED");
    Check("9 mm FMJ 23.5 cm deflection 360 m/s (Kerkhoff)", Deg(C.DeflectionAt(Fmj9(360), 0.235, gel)), 5.7, 7.4, "deg", "CALIBRATED");

    std::printf("--- Independent validation (not fitted) ---\n");
    {
        const ProjectileParams bb = SteelBB(180);
        Check("BB 180 m/s first 20 mm J/m (Maiden 2014: 98.8)", C.EnergyIn(bb, 0.02, gel) / 0.02, 88.0, 110.0, "J/m", "VALIDATION");
        Check("BB 180 m/s first 30 mm J/m (Maiden 2014: 89.6)", C.EnergyIn(bb, 0.03, gel) / 0.03, 80.0, 100.0, "J/m", "VALIDATION");
    }
    for (double v : {300.0, 420.0}) {
        char n[64]; std::snprintf(n, sizeof n, "9 mm FMJ deflection %g m/s (Kerkhoff, v-indep)", v);
        Check(n, Deg(C.DeflectionAt(Fmj9(v), 0.235, gel)), 5.7, 7.4, "deg", "VALIDATION");
    }
    {
        // .38 LRN tumbles towards the middle of the block (35.6 cm block): depth at which 90° is reached
        Options o; o.recordEvery = 4;
        const Result rr = C.Penetrate(Lrn38(), [&](const Vec3&) { return Sample{&gel, {}}; }, {0,0,0}, {1,0,0}, o);
        double s90 = -1; for (const auto& st : rr.steps) if (st.psi >= kPi / 2) { s90 = st.s; break; }
        Check(".38 LRN 90 degree yaw depth", s90 * 100, 12.0, 24.0, "cm", "VALIDATION (qualitative)");
    }
    {
        // M193 depth of 90° yaw in 10% gelatin. No direct M193 measurement: MK262 plain block 15.3 ± 1.5 cm [KA19],
        // marked yaw onset ~12 cm [KA23]. Since the data are for a different bullet, this is a consistency check.
        auto s90of = [&](const ProjectileParams& pp) {
            Options o; o.recordEvery = 1;
            const Result rr = C.Penetrate(pp, [&](const Vec3&) { return Sample{&gel, {}}; }, {0,0,0}, {1,0,0}, o);
            for (const auto& st : rr.steps) if (st.psi >= kPi / 2) return st.s;
            return -1.0;
        };
        Check("M193 90 degree yaw depth (10% gelatin)", s90of(M193()) * 100, 12.0, 19.0, "cm", "CONSISTENCY [KA19][KA23] (different bullet)");
        Info("7.62x39 90 degree yaw depth (data 17-22 cm)", s90of(Fmj762x39()) * 100, "cm",
             "joint muscle + gelatin fit is still open");
    }
    {
        const double fmj = C.EnergyIn(Fmj9(), 0.15, gel), jhp = C.EnergyIn(Jhp9(), 0.15, gel);
        Check("JHP/FMJ first 15 cm energy (Keys: clearly >)", jhp / fmj, 1.2, 2.5, "x", "VALIDATION (qualitative)");
    }
    Check(".357 SIG FN exits a 32 cm block (Keys)", C.PenetrateHomogeneous(Sig357Fn(), gel).depth * 100, 32.0, 200.0, "cm", "VALIDATION (qualitative)");

    std::printf("--- Summary table (gelatin) ---\n");
    std::printf("%-26s %8s %7s %7s %9s %7s %7s %10s %5s\n", "bullet", "depth cm", "E0 J", "E15 J", "cavity cm", "@cm", "yaw", "crush cm3", "frag");
    struct Row { const char* n; ProjectileParams p; } rows[] = {
        {"BB 4.5 mm 180 m/s", SteelBB(180)}, {".38 LRN 158 gr", Lrn38()}, {"9 mm FMJ-RN 124 gr", Fmj9()},
        {".357 SIG FMJ-FN", Sig357Fn()}, {"9 mm JHP 124 gr (1.6x)", Jhp9()}, {".45 ACP FMJ 230 gr", Fmj45()},
        {"5.56 M193 55 gr", M193()}, {"7.62x39 FMJ 123 gr", Fmj762x39()}};
    for (const auto& row : rows) {
        const Result r = C.PenetrateHomogeneous(row.p, gel);
        std::printf("%-26s %8.1f %7.0f %7.0f %9.1f %7.1f %7.0f %10.1f %5s\n", row.n, r.depth * 100, r.E0,
                    C.EnergyIn(row.p, 0.15, gel), r.maxCavD * 100, r.sMaxCav * 100, Deg(r.maxYaw), r.crushVol * 1e6,
                    r.fragmented ? "Y" : "-");
    }

    BoneTests(C);
    IcpTests(C);
    DamageTests(C);
    BleedingTests(C);
    ReentryTests(C);

    std::printf("\n%s: %d failed\n", gFail ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", gFail);
    return gFail ? 1 : 0;
}
