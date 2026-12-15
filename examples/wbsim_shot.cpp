// wbsim-shot — run one shot into a homogeneous tissue block and print the result (text or JSON).
// The JSON output makes the core usable from any language (Python, R, MATLAB, JavaScript) via a subprocess.
//
//   wbsim-shot --projectile 9mm-fmj --velocity 380 --tissue gelatin --length 0.5 --json
#include "wbsim/BallisticCore.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

struct NamedProjectile {
    const char* name;
    const char* description;
    wb::ProjectileParams (*make)();
};
const NamedProjectile kProjectiles[] = {
    {"9mm-fmj", "9x19 mm 124 gr full metal jacket, 360 m/s", [] { return wb::Fmj9(); }},
    {"9mm-jhp", "9x19 mm jacketed hollow point (expanding), 350 m/s", [] { return wb::Jhp9(); }},
    {"38-lrn", ".38 Special 158 gr lead round nose, 304.5 m/s", [] { return wb::Lrn38(); }},
    {"45-fmj", ".45 ACP 230 gr full metal jacket, 255 m/s", [] { return wb::Fmj45(); }},
    {"357sig-fn", ".357 SIG 125 gr flat nose, 410 m/s", [] { return wb::Sig357Fn(); }},
    {"556-m193", "5.56x45 mm M193 55 gr (yaws and fragments), 960 m/s", [] { return wb::M193(); }},
    {"762x39-fmj", "7.62x39 mm 123 gr full metal jacket, 715 m/s", [] { return wb::Fmj762x39(); }},
    {"steel-bb", "4.5 mm steel sphere, 150 m/s", [] { return wb::SteelBB(150.0); }},
};

struct NamedTissue {
    const char* name;
    wb::TissueParams (*make)();
};
const NamedTissue kTissues[] = {
    {"gelatin", [] { return wb::Gelatin10(); }}, {"muscle", [] { return wb::Muscle(); }},
    {"skin", [] { return wb::Skin(); }},         {"brain", [] { return wb::Brain(); }},
    {"liver", [] { return wb::Liver(); }},       {"spleen", [] { return wb::Spleen(); }},
    {"kidney", [] { return wb::Kidney(); }},     {"heart", [] { return wb::Heart(); }},
    {"lung", [] { return wb::Lung(); }},         {"fat", [] { return wb::Fat(); }},
};

void Usage() {
    std::printf("usage: wbsim-shot [--projectile NAME] [--velocity M_PER_S] [--tissue NAME] [--length M] [--json]\n\n");
    std::printf("Fires one projectile along +x into a homogeneous block and reports penetration, cavity and yaw.\n\n");
    std::printf("projectiles:\n");
    for (const auto& p : kProjectiles) std::printf("  %-11s %s\n", p.name, p.description);
    std::printf("tissues:\n ");
    for (const auto& t : kTissues) std::printf(" %s", t.name);
    std::printf("\n\ndefaults: --projectile 9mm-fmj --tissue gelatin --length 1.0 (velocity: the preset's)\n");
}

}  // namespace

int main(int argc, char** argv) {
    std::string projectile = "9mm-fmj", tissue = "gelatin";
    double velocity = 0.0, length = 1.0;
    bool haveVelocity = false;
    bool json = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        // Numbers must parse completely ("12abc" and "" are rejected, not read as 12 or 0).
        auto number = [&](const char* text) {
            char* end = nullptr;
            const double v = std::strtod(text, &end);
            if (end == text || *end != '\0') {
                std::fprintf(stderr, "error: %s: not a number: '%s'\n", a.c_str(), text);
                std::exit(2);
            }
            return v;
        };
        if (a == "--projectile")
            projectile = next();
        else if (a == "--velocity")
            velocity = number(next()), haveVelocity = true;
        else if (a == "--tissue")
            tissue = next();
        else if (a == "--length")
            length = number(next());
        else if (a == "--json")
            json = true;
        else if (a == "--help" || a == "-h") {
            Usage();
            return 0;
        } else {
            std::fprintf(stderr, "unknown argument: %s\n\n", a.c_str());
            Usage();
            return 2;
        }
    }

    const NamedProjectile* P = nullptr;
    for (const auto& p : kProjectiles)
        if (projectile == p.name) P = &p;
    const NamedTissue* T = nullptr;
    for (const auto& t : kTissues)
        if (tissue == t.name) T = &t;
    if (!P || !T) {
        std::fprintf(stderr, "unknown %s\n\n", P ? "tissue" : "projectile");
        Usage();
        return 2;
    }
    wb::ProjectileParams b = P->make();
    if (haveVelocity) b.v = velocity;  // out-of-range values are reported by CheckProjectile below
    const wb::TissueParams t = T->make();
    const wb::Core core;
    wb::Options o;
    o.maxLen = length;

    // Validate everything before integrating: errors exit with code 2, warnings are printed and the run continues.
    const wb::CheckedResult run =
        wb::PenetrateChecked(core, b, [&t](const wb::Vec3&) { return wb::Sample{&t, {}}; }, {0, 0, 0}, {1, 0, 0}, o);
    for (const wb::Issue& i : run.issues) std::fprintf(stderr, "%s\n", wb::Format(i).c_str());
    if (!run.ok) return 2;
    const wb::Result& r = run.result;

    if (json) {
        std::printf("{\n");
        std::printf("  \"projectile\": \"%s\",\n  \"tissue\": \"%s\",\n", P->name, T->name);
        std::printf("  \"impact_velocity_m_s\": %.3f,\n  \"impact_energy_j\": %.3f,\n", b.v, r.E0);
        std::printf("  \"block_length_m\": %.4f,\n  \"exited\": %s,\n", length, r.exited ? "true" : "false");
        std::printf("  \"penetration_depth_m\": %.5f,\n  \"residual_velocity_m_s\": %.3f,\n", r.depth, r.vEnd);
        std::printf("  \"energy_deposited_j\": %.3f,\n", r.E0 - r.Eend);
        std::printf("  \"max_temporary_cavity_diameter_m\": %.5f,\n  \"max_cavity_depth_m\": %.5f,\n", r.maxCavD,
                    r.sMaxCav);
        std::printf("  \"max_yaw_deg\": %.2f,\n  \"cumulative_deflection_deg\": %.3f,\n", wb::Deg(r.maxYaw),
                    wb::Deg(r.theta));
        std::printf("  \"permanent_cavity_volume_m3\": %.4e,\n", r.crushVol);
        std::printf("  \"fragmented\": %s,\n  \"expansion_ratio\": %.3f\n}\n", r.fragmented ? "true" : "false",
                    r.expanded);
    } else {
        std::printf("%s into %s (%.2f m block)\n", P->description, T->name, length);
        std::printf("  impact velocity   %8.1f m/s   energy %.0f J\n", b.v, r.E0);
        if (r.exited)
            std::printf("  exited            residual velocity %.0f m/s\n", r.vEnd);
        else
            std::printf("  depth             %8.1f cm\n", r.depth * 100);
        std::printf("  energy deposited  %8.0f J\n", r.E0 - r.Eend);
        std::printf("  max temp. cavity  %8.1f cm at %.1f cm\n", r.maxCavD * 100, r.sMaxCav * 100);
        std::printf("  max yaw           %8.0f deg\n", wb::Deg(r.maxYaw));
        std::printf("  permanent cavity  %8.1f cm^3\n", r.crushVol * 1e6);
        if (r.fragmented) std::printf("  fragmented\n");
        if (r.expanded > 1.0) std::printf("  expanded to       %8.2f x calibre\n", r.expanded);
    }
    return 0;
}
