// head_phantom.cpp — a shot through a simple head phantom (skin, skull vault, brain, skull vault, skin).
// Shows bone events (perforation, bevelling) and the closed-skull model (intracranial pressure, fractures).
#include "layered_target.h"

#include <cstdio>

int main() {
    using namespace wb;
    const Core core;
    const TissueParams skin = Skin(3), skull = SkullVault(1), brain = Brain(4);
    const example::LayeredTarget head{{{&skin, 4e-3}, {&skull, 6e-3}, {&brain, 0.15}, {&skull, 6e-3}, {&skin, 4e-3}}};

    const ProjectileParams bullet = Fmj9(360.0);
    const Result r = core.Penetrate(bullet, head, {0, 0, 0}, {1, 0, 0});

    std::printf("9 mm FMJ, 360 m/s, head phantom (4 mm skin, 6 mm vault, 15 cm brain)\n");
    std::printf("  exited: %s, residual velocity %.0f m/s\n", r.exited ? "yes" : "no", r.vEnd);
    const char* kinds[] = {"perforation", "embedded", "ricochet"};
    for (const BoneEvent& e : r.boneEvents)
        std::printf("  bone: %-11s  defect %.1f -> %.1f mm  bevelled %-3s  v %.0f -> %.0f m/s\n",
                    kinds[static_cast<int>(e.kind)], e.arrivalD * 1e3, e.departureD * 1e3,
                    e.beveled ? "yes" : "no", e.vBefore, e.vAfter);

    const IntracranialResult icp = Intracranial(core.K, r, {brain.id}, bullet.m);
    std::printf("  energy deposited in brain   %.0f J\n", icp.energyBrain);
    std::printf("  pressure at skull wall      %.0f kPa\n", icp.pWall / 1e3);
    std::printf("  pressure near the path      %.0f kPa%s\n", icp.pNear / 1e3,
                icp.pNearExtrapolated ? " (extrapolated)" : "");
    std::printf("  P(indirect fracture)        %.2f\n", icp.probIndirect);
    std::printf("  P(explosive fracture)       %.2f\n", icp.probExplosive);
    for (const RadialFractureSet& rf : icp.radials)
        std::printf("  radial fractures at bone event %d: %d lines, ~%.1f cm\n",
                    rf.boneEventIndex, rf.count, rf.length * 100);
    return r.boneEvents.empty() ? 1 : 0;
}
