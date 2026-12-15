// SPDX-License-Identifier: MIT
// wbsim/intracranial.h — Closed-skull pressure and fracture model (Intracranial).
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "penetration.h"

namespace wb {

// ---------------------------------------------------------------- closed skull
// Karger 1995: widespread skull fracture is caused by the pressure that the temporary cavity in the brain creates inside the closed skull.
// Two separate pressures:
//  pWall: pressure on the inner surface of the skull → drives indirect and concentric fractures. p = k·E_brain (Dittmann).
//  pNear: pressure near the bullet path → brain tissue expulsion / backspatter, local damage. p = a·F^b (Watkins).
// Radial (secondary) fractures form before the pressure, through local energy transfer at bone perforation (Karger; Smith 1987).

struct RadialFractureSet {
    int boneEventIndex = -1;  // perforation in Result::boneEvents
    int count = 0;
    double length = 0;        // m (mean per line)
    double energyInBone = 0;  // J, deposited in the plate
};

struct IntracranialResult {
    double energyBrain = 0;   // J
    double peakForceBrain = 0;// N
    double pWall = 0, pNear = 0;      // Pa
    bool pNearExtrapolated = false;   // peak dE/dx above the calibration range: pNear unreliable
    double probIndirect = 0, probExplosive = 0;
    bool indirect = false, explosive = false;
    int concentricGenerations = 0;    // Hart 2005: number of generations increases with energy (numerical relation is an ESTIMATE)
    double concentricRadius = 0;      // m, radius of the first concentric ring
    double tConcentric = 0;           // s, time of concentric/indirect fracture (radials at t=0)
    std::vector<RadialFractureSet> radials;
};

inline double Logistic(double x) { return 1.0 / (1.0 + std::exp(-x)); }

// r: Penetrate result. brainIds: ids of soft tissues inside the skull. m: projectile mass (for radial energy).
// If rng is empty, the event is taken to occur when its probability is ≥ 0.5.
inline IntracranialResult Intracranial(const Constants& K, const Result& r, const std::vector<int>& brainIds,
                                       double m, const std::function<double()>& rng = {}) {
    IntracranialResult I;
    for (int id : brainIds) {
        if (id < 0) continue;
        if (id < (int)r.energyByTissue.size()) I.energyBrain += r.energyByTissue[id];
        if (id < (int)r.maxForceByTissue.size()) I.peakForceBrain = std::fmax(I.peakForceBrain, r.maxForceByTissue[id]);
    }
    I.pWall = K.icpWallPerJ * I.energyBrain;
    I.pNear = I.peakForceBrain > 0 ? K.icpNearA * std::pow(I.peakForceBrain, K.icpNearB) : 0.0;
    I.pNearExtrapolated = I.peakForceBrain > K.icpNearFMaxCal;
    if (I.pWall > 0) {
        I.probIndirect = Logistic(std::log(I.pWall / K.pIndirect50) / K.pLogWidth);
        I.probExplosive = Logistic(std::log(I.pWall / K.pExplosive50) / K.pLogWidth);
    }
    const double r1 = rng ? rng() : -1.0, r2 = rng ? rng() : -1.0;
    I.indirect = r1 >= 0 ? r1 < I.probIndirect : I.probIndirect >= 0.5;
    I.explosive = r2 >= 0 ? r2 < I.probExplosive : I.probExplosive >= 0.5;
    if (I.explosive) I.indirect = true;

    double maxRadialLen = 0;
    for (int i = 0; i < (int)r.boneEvents.size(); ++i) {
        const BoneEvent& e = r.boneEvents[i];
        if (e.kind == EBoneEvent::Ricochet) continue;
        RadialFractureSet rf; rf.boneEventIndex = i;
        rf.energyInBone = 0.5 * m * (e.vBefore * e.vBefore - e.vAfter * e.vAfter);
        if (rf.energyInBone > K.radialRefEnergy * 0.5) {
            rf.count = (int)std::lround(std::fmin(8.0, std::fmax(0.0, 2.0 + 1.5 * std::log(rf.energyInBone / K.radialRefEnergy))));
            rf.length = std::fmin(0.08, K.radialLenPerSqrtJ * std::sqrt(rf.energyInBone));
        }
        maxRadialLen = std::fmax(maxRadialLen, rf.length);
        I.radials.push_back(rf);
    }
    if (I.indirect) {
        // Concentric fracture: ring connecting the radials (Karger; Smith 1987). Number of generations from log pressure.
        I.concentricGenerations = std::max(1, std::min(4, 1 + (int)std::floor(std::log2(I.pWall / K.pIndirect50))));
        I.concentricRadius = 0.6 * maxRadialLen;
        I.tConcentric = K.concentricTime;
    }
    return I;
}

} // namespace wb
