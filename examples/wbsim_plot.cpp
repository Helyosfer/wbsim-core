// SPDX-License-Identifier: MIT
// wbsim-plot: SVG charts and CSV tables of a scenario's path profile, and the figures used in the documentation.
//
//   wbsim-plot --scenario examples/scenarios/gelatin_block.json --plot profile --out profile.svg --csv steps.csv
//   wbsim-plot --figures docs/figures          regenerate the documentation figures (docs/FIGURES.md)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "wbsim/BallisticCore.h"
#include "wbsim/io/csv.h"
#include "wbsim/io/scenario.h"
#include "wbsim/io/svg.h"

namespace {

namespace svg = wb::io::svg;

void Usage() {
    std::printf("usage: wbsim-plot --scenario FILE.json [--plot profile|energy|velocity|yaw] [--every N]\n");
    std::printf("                  [--out FILE.svg] [--csv FILE.csv]\n");
    std::printf("       wbsim-plot --figures DIR\n\n");
    std::printf("Draws the path profile of a scenario (docs/SCENARIOS.md) as SVG (default: to stdout) and/or writes\n");
    std::printf("the step records as CSV. --figures regenerates the documentation figures (docs/FIGURES.md).\n");
}

bool WriteFile(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    f << text;
    if (!f) {
        std::fprintf(stderr, "error: cannot write '%s'\n", path.c_str());
        return false;
    }
    return true;
}

wb::Result Trace(const wb::io::Scenario& sc, int every) {
    wb::io::Scenario s = sc;
    s.options.recordEvery = every;
    static const wb::Core core;
    return wb::io::RunScenario(core, s);
}

wb::io::Scenario Block(const char* projectile, const char* tissue, double length) {
    wb::io::Scenario sc;
    const wb::io::ProjectilePreset* p = wb::io::FindProjectilePreset(projectile);
    const wb::io::TissuePreset* t = wb::io::FindTissuePreset(tissue);
    if (!p || !t) {
        std::fprintf(stderr, "internal error: unknown preset\n");
        std::exit(3);
    }
    sc.projectilePreset = projectile;
    sc.projectile = p->make();
    wb::io::Layer L;
    L.tissue = t->make();
    L.tissue.id = 0;
    L.thickness = length;
    L.presetName = tissue;
    sc.layers.push_back(L);
    sc.options.maxLen = length;
    return sc;
}

std::string ProjectileLabel(const wb::io::Scenario& sc) {
    if (sc.projectilePreset.empty()) return "custom projectile";
    const wb::io::ProjectilePreset* p = wb::io::FindProjectilePreset(sc.projectilePreset);
    return p ? p->description : sc.projectilePreset;
}

/** Temporary and permanent cavity radius along the path, drawn mirrored about the path. */
svg::Chart ProfileChart(const wb::Result& r, const std::string& title, const std::string& subtitle) {
    svg::Chart c;
    c.title = title;
    c.subtitle = subtitle;
    c.xLabel = "path in tissue (cm)";
    c.yLabel = "radius (cm)";
    c.absYTicks = true;
    svg::Series tmp, perm;
    tmp.name = "temporary cavity (peak radius)";
    tmp.kind = svg::Kind::Mirror;
    tmp.opacity = 0.35;
    perm.name = "permanent cavity (crushed tissue)";
    perm.kind = svg::Kind::Mirror;
    perm.opacity = 1.0;
    for (const wb::StepRecord& k : r.steps) {
        tmp.x.push_back(100.0 * k.s);
        tmp.y.push_back(100.0 * k.cavR);
        perm.x.push_back(100.0 * k.s);
        perm.y.push_back(100.0 * std::sqrt(k.crushA / wb::kPi));
    }
    c.series = {tmp, perm};
    c.note = "wbsim-core model output. Cavity radius r = sqrt(F / (pi p_cav)); permanent cavity = projected area. "
             "docs/MODEL.md";
    return c;
}

svg::Chart LineChart(const wb::Result& r, const std::string& what, const std::string& title,
                     const std::string& subtitle) {
    svg::Chart c;
    c.title = title;
    c.subtitle = subtitle;
    c.xLabel = "path in tissue (cm)";
    svg::Series s;
    s.kind = svg::Kind::Line;
    for (const wb::StepRecord& k : r.steps) {
        s.x.push_back(100.0 * k.s);
        if (what == "energy")
            s.y.push_back(k.force);
        else if (what == "velocity")
            s.y.push_back(k.v);
        else
            s.y.push_back(wb::Deg(k.psi));
    }
    s.name = what;
    c.yLabel = what == "energy"     ? "energy deposited per path length (J/m)"
               : what == "velocity" ? "velocity (m/s)"
                                    : "yaw (deg)";
    c.series = {s};
    return c;
}

int Figures(const std::string& dir) {
    // 1-2. Wound profiles in 10 % gelatin.
    {
        const wb::Result r = Trace(Block("9mm-fmj", "gelatin", 1.0), 8);
        if (!WriteFile(dir + "/wound_profile_9mm_fmj.svg",
                       svg::Render(ProfileChart(r, "Wound profile: 9 mm FMJ in 10 % gelatin",
                                                "9x19 mm 124 gr full metal jacket at 360 m/s. The bullet yaws, "
                                                "travels base-first and stops at 51 cm."))))
            return 1;
    }
    {
        const wb::Result r = Trace(Block("556-m193", "gelatin", 1.0), 8);
        if (!WriteFile(dir + "/wound_profile_556_m193.svg",
                       svg::Render(ProfileChart(r, "Wound profile: 5.56 mm M193 in 10 % gelatin",
                                                "55 gr at 960 m/s. The bullet yaws, fragments at about 14 cm, and the "
                                                "temporary cavity peaks there."))))
            return 1;
    }
    // 3. Energy deposition of handgun bullets.
    {
        svg::Chart c;
        c.title = "Energy deposited along the path: handgun bullets in 10 % gelatin";
        c.subtitle = "dE/dx of the drag force. Yawing bullets peak when side-on; the hollow point peaks as it expands.";
        c.xLabel = "path in tissue (cm)";
        c.yLabel = "energy deposited per path length (J/m)";
        const char* names[][2] = {
            {"9mm-fmj", "9 mm FMJ"}, {"9mm-jhp", "9 mm JHP"}, {"45-fmj", ".45 ACP FMJ"}, {"357sig-fn", ".357 SIG FN"}};
        for (const auto& n : names) {
            const wb::Result r = Trace(Block(n[0], "gelatin", 1.0), 8);
            svg::Series s;
            s.name = n[1];
            s.endLabel = true;
            for (const wb::StepRecord& k : r.steps) {
                s.x.push_back(100.0 * k.s);
                s.y.push_back(k.force);
            }
            c.series.push_back(s);
        }
        c.xMin = 0.0;
        c.xMax = 80.0;
        c.note = "wbsim-core model output (presets in docs/PARAMETERS.md). Not a measure of effectiveness.";
        if (!WriteFile(dir + "/energy_deposition_handgun.svg", svg::Render(c))) return 1;
    }
    // 4. Calibration: steel sphere depth vs velocity against the published regression it was fitted to.
    {
        static const wb::Core core;
        const wb::TissueParams gel = wb::Gelatin10();
        svg::Chart c;
        c.title = "Calibration: 4.5 mm steel sphere in 10 % gelatin";
        c.subtitle =
            "Model depth against the Jussila 2004 regression l = 0.594 v - 21.92 mm (+/- 5 mm) it was fitted to.";
        c.xLabel = "impact velocity (m/s)";
        c.yLabel = "penetration depth (mm)";
        svg::Series band, model, fackler;
        band.name = "Jussila 2004, regression +/- 5 mm";
        band.kind = svg::Kind::Band;
        band.opacity = 0.22;
        model.name = "wbsim-core model";
        model.kind = svg::Kind::Line;
        model.slot = 0;
        band.slot = 0;
        fackler.name = "Fackler 1985, 85 +/- 5 mm at 180 m/s";
        fackler.kind = svg::Kind::Points;
        fackler.slot = 1;
        for (double v = 120.0; v <= 250.0 + 1e-9; v += 5.0) {
            band.x.push_back(v);
            band.lo.push_back(0.594 * v - 21.92 - 5.0);
            band.hi.push_back(0.594 * v - 21.92 + 5.0);
            model.x.push_back(v);
            model.y.push_back(1000.0 * core.PenetrateHomogeneous(wb::SteelBB(v), gel).depth);
        }
        fackler.x = {180.0};
        fackler.y = {85.0};
        fackler.err = {5.0};
        c.series = {band, model, fackler};
        c.yMin = 40.0;
        c.xMax = 250.0;
        c.note =
            "Label: CALIBRATED (the strength term of gelatin was fitted to these data). Sources: docs/REFERENCES.md";
        if (!WriteFile(dir + "/calibration_steel_sphere.svg", svg::Render(c))) return 1;
    }
    std::printf("wrote 4 figures to %s\n", dir.c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string file, plot = "profile", out, csv, figures;
    int every = 4;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "error: missing value for %s\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--scenario")
            file = next();
        else if (a == "--plot")
            plot = next();
        else if (a == "--out")
            out = next();
        else if (a == "--csv")
            csv = next();
        else if (a == "--figures")
            figures = next();
        else if (a == "--every") {
            const std::string v = next();
            char* end = nullptr;
            const long n = std::strtol(v.c_str(), &end, 10);
            if (end == v.c_str() || *end != '\0' || n < 1 || n > 100000) {
                std::fprintf(stderr, "error: --every must be an integer in [1, 100000]\n");
                return 2;
            }
            every = static_cast<int>(n);
        } else if (a == "--help" || a == "-h") {
            Usage();
            return 0;
        } else {
            std::fprintf(stderr, "error: unknown argument: %s\n\n", a.c_str());
            Usage();
            return 2;
        }
    }
    if (!figures.empty()) return Figures(figures);
    if (file.empty()) {
        Usage();
        return 2;
    }
    if (plot != "profile" && plot != "energy" && plot != "velocity" && plot != "yaw") {
        std::fprintf(stderr, "error: --plot must be profile, energy, velocity or yaw\n");
        return 2;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "error: cannot open scenario file '%s'\n", file.c_str());
        return 2;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    wb::io::Scenario sc;
    std::vector<wb::Issue> issues;
    const bool ok = wb::io::LoadScenario(buf.str(), sc, issues);
    for (const wb::Issue& i : issues) std::fprintf(stderr, "%s\n", wb::Format(i).c_str());
    if (!ok) return 2;

    const wb::Result r = Trace(sc, every);
    const std::string sub = ProjectileLabel(sc);
    const svg::Chart chart = plot == "profile" ? ProfileChart(r, "Wound profile: " + file, sub)
                                               : LineChart(r, plot, plot + " along the path: " + file, sub);
    if (!csv.empty() && !WriteFile(csv, wb::io::StepsToCsv(sc, r))) return 1;
    const std::string svgText = svg::Render(chart);
    if (!out.empty()) return WriteFile(out, svgText) ? 0 : 1;
    if (csv.empty()) std::fputs(svgText.c_str(), stdout);
    return 0;
}
