// SPDX-License-Identifier: MIT
// wbsim/presets.h — Projectile presets used by the validation suite.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <cmath>

#include "projectile.h"

namespace wb {

// ---------------------------------------------------------------- projectile presets
inline double Grain(double g) { return g * 6.479891e-5; }
inline double Inch(double x) { return x * 0.0254; }

constexpr double kYawPistolRound = 0.0475;  // CALIBRATED
constexpr double kYawRifle556 = 0.04;       // CALIBRATED (single point): Berlin M193, swine thigh 111 mm, Ed 211 J
constexpr double kYawRifle762x39 = 0.063;   // CALIBRATED: Jussila Table 7, 7.62x39 four series (80–203 mm)

inline ProjectileParams SteelBB(double v) {
    ProjectileParams p; p.d = 4.5e-3; p.L = 4.5e-3; p.m = 7850.0 * kPi / 6.0 * std::pow(4.5e-3, 3);
    p.v = v; p.nose = ENose::Sphere; p.psi0 = 0; return p;
}
inline ProjectileParams Lrn38() { ProjectileParams p; p.d = 9.07e-3; p.m = Grain(158); p.L = Inch(0.73); p.v = 304.5; p.yawLen = kYawPistolRound; return p; }
inline ProjectileParams Fmj9(double v = 360) { ProjectileParams p; p.d = 9.01e-3; p.m = Grain(124); p.L = 15.5e-3; p.v = v; p.yawLen = kYawPistolRound; return p; }
inline ProjectileParams Sig357Fn() { ProjectileParams p; p.d = 9.02e-3; p.m = Grain(125); p.L = 14.5e-3; p.v = 410; p.nose = ENose::Flat; return p; }
inline ProjectileParams Jhp9() { ProjectileParams p = Fmj9(350); p.yawLen = kNoYaw; p.hasExp = true; p.exp = {1.6, 250, 0.02}; return p; }
inline ProjectileParams Fmj45() { ProjectileParams p; p.d = 11.48e-3; p.m = Grain(230); p.L = 17e-3; p.v = 255; p.yawLen = kYawPistolRound; return p; }
inline ProjectileParams M193() {
    ProjectileParams p; p.d = 5.69e-3; p.m = Grain(55); p.L = 19e-3; p.v = 960; p.nose = ENose::Spitzer; p.yawLen = kYawRifle556;
    p.frag.enabled = true; p.frag.v50 = 760; p.frag.width = 40; p.frag.massLoss = 0.4; p.frag.cdMul = 1.8; return p;
}
inline ProjectileParams Fmj762x39() { ProjectileParams p; p.d = 7.92e-3; p.m = Grain(123); p.L = 26e-3; p.v = 715; p.nose = ENose::Spitzer; p.yawLen = kYawRifle762x39; return p; }

} // namespace wb
