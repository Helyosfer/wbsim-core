// SPDX-License-Identifier: MIT
// wbsim/projectile.h — Projectile parameters (nose shape, expansion, fragmentation).
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <cstdint>

#include "vec3.h"

namespace wb {

enum class ENose : uint8_t { Sphere, Round, Flat, HollowPoint, Spitzer };

struct Expansion { double ratio = 1.0, vMin = 0.0, len = 0.02; };          // ESTIMATE
struct Fragmentation { double v50 = 0, width = 40, massLoss = 0.4, cdMul = 1.8; bool enabled = false; };

struct ProjectileParams {
    double d = 9e-3, m = 8e-3, L = 15e-3;  // diameter, mass, length
    double v = 360;                         // impact velocity
    ENose nose = ENose::Round;
    double yawLen = kNoYaw;                 // Lg (m); kNoYaw (infinity) = stays nose-forward
    double psi0 = Rad(2.0);                 // entry yaw; Fackler 1987: 1–3°
    bool hasExp = false; Expansion exp;
    Fragmentation frag;
};

} // namespace wb
