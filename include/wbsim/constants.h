// SPDX-License-Identifier: MIT
// wbsim/constants.h — Calibration constants of the penetration, bone, skull and damage models.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include "vec3.h"

namespace wb {

// Calibration constants. If changed, the validation tests must be re-run.
struct Constants {
    double cdSphere = 0.25;   // CALIBRATED (BB)
    double cdRound  = 0.25;   // assumption: round nose ≈ spherical cap
    double cdFlat   = 0.38;   // ESTIMATE
    double cdSpitzer = 0.09;  // CALIBRATED: pointed (rifle) nose, Jussila 2005 Table 7 pig thigh, 7.62x39 four series (fit_damage.cpp)
    double cdHP     = 0.38;   // ESTIMATE (expanded tip ≈ flat face)
    double cdSide   = 0.58;   // CALIBRATED (.38 LRN 52.5 cm + Keys 2015 E15)
    double cdBase   = 0.38;   // ESTIMATE
    double pCav     = 3.3e5;  // Pa, CALIBRATED (Keys 2015, 9 mm FMJ peak cavity ≈ 10 cm)
    double kLift    = 1.75;   // CALIBRATED (Kerkhoff 2023, 6.55° at 23.5 cm)
    double rhoRef   = 1040.0; // yaw length is defined relative to this density
    double sideAreaFactor = 0.9; // side projection = 0.9·d·L (ogive approximation)
    double fragYaw  = kPi / 3;   // fragmentation occurs at ψ > 60°
    // Bone
    double boneYawKickMax = Rad(10.0); // ESTIMATE: bone contact induces early yaw (Karger 1995), magnitude unsourced
    double bevelLogMu = 0.650;   // Quatrehomme & İşcan 1998 Table 3: entry inner/outer area ratio, n=35 skull wounds, lognormal
    double bevelLogSd = 0.502;   //   (geometric mean 1.92; median 1.65; quartiles 1.33–2.37)
    double exitBevelProb = 2.0 / 3.0; // Quatrehomme & İşcan 1997: external bevel in ~2/3 of exits (at entries ~always)
    int fragLargeCount = 3, fragSmallCount = 8; // ESTIMATE (visual)
    double fragLargeMassShare = 0.6;            // ESTIMATE (visual)
    double fragLargeSpeed = 0.3, fragSmallSpeed = 0.6; // × projectile velocity after the plate, ESTIMATE (visual)
    // Closed skull (see Intracranial)
    double icpWallPerJ = 0.60e3;   // Pa/J, CALIBRATED: Dittmann 1989 (as cited by Karger 1995), pressure beneath the skull, two points within 6%
    double icpNearA = 76.2;        // Pa·N^-b, CALIBRATED: Watkins 1988 central pressure ~ power law in peak dE/dx
    double icpNearB = 1.323;       // exponent b of the same power law, CALIBRATED (Watkins 1988)
    double pIndirect50 = 120e3;    // Pa, ESTIMATE: 50% threshold for indirect (orbital roof etc.) fracture
    double pExplosive50 = 250e3;   // Pa, ESTIMATE: 50% threshold for "explosive" comminuted fracture. Placed between handgun (≤ ~190 kPa in head phantom) and
                                   //   rifle (≥ ~330 kPa; 2022 synthetic head: 10/10 hydraulic burst)
    double pLogWidth = 0.2;        // logistic width, on ln(p) scale, ESTIMATE
    double icpNearFMaxCal = 2266;  // N: highest peak dE/dx in the Watkins calibration; above it is extrapolation
    double radialRefEnergy = 5.0;  // J, ESTIMATE: radial fracture count = 2 + 1.5·ln(ΔE/ref)
    double radialLenPerSqrtJ = 0.004; // m/√J, ESTIMATE: radial fracture length ∝ √ΔE (at most 8 cm)
    double concentricTime = 2.5e-3;   // s, Zhang 2005: peak cavity at 2.5 ms for 9 mm (generalisation ESTIMATE)
    // Damage (see AssessDamage)
    double devitPerJ = 3.4e-4;     // kg/J, CALIBRATED: Jussila 2005 Table 7, 11 non-deforming series (N=99), N-weighted; series range 1.2e-4–7.8e-4
    double cavityShareMuscle = 0.387; // Janzon & Seeman 1985: suppressing the cavity with a plaster cast gives 0.31 → 0.19 g/J
};

} // namespace wb
