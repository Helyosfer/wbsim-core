// SPDX-License-Identifier: MIT
// wbsim/projectile.h — Projectile parameters (nose shape, expansion, fragmentation).
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <cstdint>

#include "vec3.h"

namespace wb {

enum class ENose : uint8_t { Sphere, Round, Flat, HollowPoint, Spitzer };

// Expanding (hollow-point) bullet: the diameter opens linearly from d to ratio·d over the first len of tissue path,
// if the first impact velocity is at least vMin (docs/MODEL.md §5.4).
struct Expansion {
    double ratio = 1.0;   // final diameter / d. ESTIMATE per preset (Jhp9: 1.6)
    double vMin = 0.0;    // m/s, lowest impact velocity that opens the nose. ESTIMATE per preset (Jhp9: 250)
    double len = 0.02;    // m, tissue path over which the nose opens. ESTIMATE
};
// Fragmenting bullet: logistic probability in impact velocity; fragments when yaw passes Constants::fragYaw
// (docs/MODEL.md §5.3).
struct Fragmentation {
    double v50 = 0;          // m/s, impact velocity with 50 % fragmentation probability. M193: 760, SOURCE (not peer reviewed)
    double width = 40;       // m/s, logistic width. ESTIMATE
    double massLoss = 0.4;   // fraction of mass shed at fragmentation (fragments are not tracked). ESTIMATE
    double cdMul = 1.8;      // drag multiplier of the remaining core after fragmentation. ESTIMATE
    bool enabled = false;    // false: never fragments
};

struct ProjectileParams {
    double d = 9e-3, m = 8e-3, L = 15e-3;  // m diameter, kg mass, m length
    double v = 360;                         // m/s, impact velocity
    ENose nose = ENose::Round;              // nose shape: selects the nose drag coefficient in Constants
    double yawLen = kNoYaw;                 // Lg (m); kNoYaw (infinity) = stays nose-forward
    double psi0 = Rad(2.0);                 // rad, entry yaw; Fackler 1987: 1–3°
    bool hasExp = false; Expansion exp;     // expanding bullet (see Expansion)
    Fragmentation frag;                     // fragmenting bullet (see Fragmentation)
};

} // namespace wb
