// gelatin_block.cpp — 9 mm FMJ into a block of 10% ballistic gelatin.
// Prints a summary and a depth profile (velocity, yaw, force, temporary cavity diameter) as CSV.
#include "wbsim/BallisticCore.h"

#include <cstdio>

int main() {
    using namespace wb;
    const Core core;
    const TissueParams gel = Gelatin10();
    const ProjectileParams bullet = Fmj9(360.0);  // 124 gr FMJ, 360 m/s

    Options opt;
    opt.recordEvery = 40;  // one record every 40 steps = 1 cm (step is 0.25 mm)
    const Result r = core.Penetrate(bullet, [&gel](const Vec3&) { return Sample{&gel, {}}; },
                                    {0, 0, 0}, {1, 0, 0}, opt);

    std::printf("9 mm FMJ, 360 m/s, 10%% gelatin\n");
    std::printf("  penetration depth      %6.1f cm\n", r.depth * 100);
    std::printf("  impact energy          %6.0f J\n", r.E0);
    std::printf("  max temporary cavity   %6.1f cm (at %.1f cm)\n", r.maxCavD * 100, r.sMaxCav * 100);
    std::printf("  max yaw                %6.0f deg\n", Deg(r.maxYaw));
    std::printf("  permanent cavity       %6.1f cm^3\n\n", r.crushVol * 1e6);

    std::printf("depth_cm,velocity_ms,yaw_deg,force_N,cavity_diameter_cm\n");
    for (const StepRecord& s : r.steps)
        std::printf("%.1f,%.1f,%.1f,%.0f,%.2f\n", s.s * 100, s.v, Deg(s.psi), s.force, 2 * s.cavR * 100);
    return r.depth > 0 ? 0 : 1;
}
