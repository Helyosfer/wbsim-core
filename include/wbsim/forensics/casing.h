// SPDX-License-Identifier: MIT
// wbsim/forensics/casing.h — Cartridge case ejection model.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "../vec3.h"

namespace wb {

// ---------------------------------------------------------------- cartridge cases and range of fire
// Rule-based model for the scenario layer (docs/REFERENCES.md; docs/MODEL.md). Not coupled to the core projectile
// physics; the numbers are here, labeled (SOURCE / ESTIMATE, citations in docs/REFERENCES.md). Deterministic: every choice comes
// from a seed (scenario id, shot, casing); the same scenario always gives the same result. Distribution SHAPES (normal, triangular, uniform)
// are ESTIMATES; means, SDs and extremes are from sources. Angle θ: degrees to the right of the firing direction (0 forward, 90 right, 180 rear,
// -90 left; in the host frame from +X toward +Y). Distance r: from the weapon (ground projection of the muzzle), m.
namespace casing {

enum class Weapon { Pistol, Rifle, Revolver, ManualAction, Caseless };
enum class Grip { Normal, OneHandCanted, Moving, CantLeft90, CantRight90, MuzzleSlightlyDown, MuzzleDown, PushForward, Loose };
enum class Ground { Hard, Soft, Water };

struct Constants {
    // Pistol, normal grip. SOURCE [KM2] pp. 19–20 (8 weapons, N = 700): θ mean 139°, SD 22°; r mean 2.38 m,
    // SD 0.80 m, extremes 0.57–5.85 m. Normal shape SOURCE [KM35] p. 8 (single weapon). Clipping = truncated normal (out-of-range draws are
    // redrawn) ESTIMATE.
    double pistolThetaMean = 139.0, pistolThetaSd = 22.0;
    double pistolRMean = 2.38, pistolRSd = 0.80, pistolRMin = 0.57, pistolRMax = 5.85;
    // Rifle. θ: 94% right-front (SOURCE [KM7] internal p. 008), there truncated normal with mean 34°, SD 20° [0°, 90°] (SOURCE [KM34]
    // p. 8, .22 LR only; transfer to 7.62×39 is an ESTIMATE), remaining 6% uniform over 90°–120° (range ESTIMATE). r: triangular 1.9 – mode 6.2
    // – 9.0 m (extremes and mean 5.7 m SOURCE [KM7]; triangular shape ESTIMATE).
    double rifleFrontShare = 0.94, rifleThetaMean = 34.0, rifleThetaSd = 20.0, rifleThetaMax = 90.0, rifleSideMax = 120.0;
    double rifleRMin = 1.9, rifleRMode = 6.2, rifleRMax = 9.0;
    // OneHandCanted: 29.2% right-rear [90°, 180°] (base distribution truncated to that quadrant), the rest uniform over the 270° arc; r normal
    // 1.4 m, SD 0.6 m, [0.09, 4.20] m. SOURCE [KM2] pp. 20–21 (29.2%, extremes); 1.4 / 0.6 midpoint of the quartile values (calculation);
    // uniform arc ESTIMATE.
    double cantedRightRearShare = 0.292, cantedRMean = 1.4, cantedRSd = 0.6, cantedRMin = 0.09, cantedRMax = 4.20;
    // Moving: θ normal 161°, SD 58°; r normal 1.13 m, SD 0.55 m, [0.18, 3.64] m. SOURCE [KM2] pp. 24–25; 0.55 calculated;
    // shape ESTIMATE.
    double movingThetaMean = 161.0, movingThetaSd = 58.0, movingRMean = 1.13, movingRSd = 0.55, movingRMin = 0.18, movingRMax = 3.64;
    // CantRight90: r uniform 0–0.5 m ("at the feet" SOURCE [K10] p. 261 qualitative; 0.5 ESTIMATE).
    double cantRightRMax = 0.5;
    // MuzzleSlightlyDown: θ − 28°, SD × 0.7, r × 0.89. SOURCE [KM35] pp. 6, 8 (calculated; single weapon, generalization ESTIMATE).
    double slightDownShift = 28.0, slightDownSdMul = 0.7, slightDownRMul = 0.89;
    // MuzzleDown (≥ 45°): θ − 45° (direction SOURCE [K10] pp. 253, 258 qualitative; 45° ESTIMATE).
    double downShift = 45.0;
    // PushForward: 0.6–3.0 m added along the firing direction (SOURCE [K10] p. 260; uniform ESTIMATE).
    double pushMin = 0.6, pushMax = 3.0;
    // Loose: r × 0.5, 10% jams (casing stays in the weapon). Qualitative SOURCE [K10] pp. 250, 260; numbers ESTIMATE.
    double looseRMul = 0.5, looseJamShare = 0.10;
    // No magazine: 80% of casings drop out of the magazine well, r 0–0.3 m, θ uniform. Occurrence SOURCE [KM5] pp. 1, 3; 80% and 0.3 m ESTIMATE.
    double noMagWellShare = 0.80, noMagWellRMax = 0.3;
    // Manual action: if the casing is extracted by hand, it lands within 0–1 m of the shooter (SOURCE [K10] p. 262 qualitative; 0–1 m ESTIMATE).
    double manualRMax = 1.0;
    // Landing zone (check of a casing in the scene): for normal distributions mean ± zoneSigma × SD (3 SD ≈ 99.7%; ESTIMATE choice).
    double zoneSigma = 3.0;
};

/** splitmix64: deterministic, portable. */
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t Next() { uint64_t z = (s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
    double U() { return (double)(Next() >> 11) * (1.0 / 9007199254740992.0); }                 // [0, 1)
    double N() { const double u1 = 1.0 - U(), u2 = U(); return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * kPi * u2); }  // Box–Muller
    double Normal(double m, double sd) { return m + sd * N(); }
    /** Truncated normal [lo, hi]: out-of-range draws are redrawn (at most 64 times, then clipped). */
    double TruncNormal(double m, double sd, double lo, double hi) {
        for (int i = 0; i < 64; ++i) { const double x = Normal(m, sd); if (x >= lo && x <= hi) return x; }
        return std::min(hi, std::max(lo, m));
    }
    double Uniform(double lo, double hi) { return lo + (hi - lo) * U(); }
    double Triangular(double lo, double mode, double hi) {
        const double u = U(), c = (mode - lo) / (hi - lo);
        return u < c ? lo + std::sqrt(u * (hi - lo) * (mode - lo)) : hi - std::sqrt((1.0 - u) * (hi - lo) * (hi - mode));
    }
};

/** Seed: FNV-1a (scenario id) mixed with shot and casing number. */
inline uint64_t SeedOf(const char* caseId, int shot, int casingNo) {
    uint64_t h = 1469598103934665603ull;
    for (const char* p = caseId; p && *p; ++p) { h ^= (unsigned char)*p; h *= 1099511628211ull; }
    h ^= (uint64_t)(uint32_t)shot * 0x9E3779B97F4A7C15ull; h *= 1099511628211ull;
    h ^= (uint64_t)(uint32_t)casingNo * 0xC2B2AE3D27D4EB4Full; h *= 1099511628211ull;
    return h;
}

/** Wraps an angle to (-180, 180]. */
inline double WrapDeg(double a) { a = std::fmod(a, 360.0); if (a <= -180.0) a += 360.0; if (a > 180.0) a -= 360.0; return a; }

inline bool Ejects(Weapon w) { return w == Weapon::Pistol || w == Weapon::Rifle; }

struct Drop {
    bool ejected = false;   // a casing dropped into the scene
    bool jammed = false;    // jam: casing stayed in the weapon (Loose)
    bool lost = false;      // fell into water
    bool manual = false;    // manual action: position does not indicate the firing position
    double thetaDeg = 0.0;  // to the right of the firing direction
    double rM = 0.0;        // from the weapon (on the ground)
    double pushM = 0.0;     // PushForward: extra along the firing direction
};

/** Where a casing lands (relative to the firing direction). manualExtract: for manual action, whether the casing was extracted next to the shooter. */
inline Drop Eject(const Constants& C, Weapon w, Grip g, bool magazine, Ground ground, uint64_t seed, bool manualExtract = false) {
    Drop d;
    Rng R(seed);
    if (w == Weapon::Revolver || w == Weapon::Caseless) return d;   // stays in the cylinder (SOURCE [K10] p. 262) / caseless
    if (w == Weapon::ManualAction) {
        if (!manualExtract) return d;
        d.ejected = d.manual = true;
        d.thetaDeg = R.Uniform(-180.0, 180.0);
        d.rM = C.manualRMax * std::sqrt(R.U());
    } else if (w == Weapon::Rifle) {
        d.ejected = true;
        d.thetaDeg = R.U() < C.rifleFrontShare ? R.TruncNormal(C.rifleThetaMean, C.rifleThetaSd, 0.0, C.rifleThetaMax)
                                               : R.Uniform(C.rifleThetaMax, C.rifleSideMax);
        d.rM = R.Triangular(C.rifleRMin, C.rifleRMode, C.rifleRMax);
    } else {
        d.ejected = true;
        if (g == Grip::Loose && R.U() < C.looseJamShare) { d.ejected = false; d.jammed = true; return d; }
        if (!magazine && R.U() < C.noMagWellShare) {
            d.thetaDeg = R.Uniform(-180.0, 180.0);
            d.rM = R.Uniform(0.0, C.noMagWellRMax);
        } else {
            double tm = C.pistolThetaMean, ts = C.pistolThetaSd;
            switch (g) {
            case Grip::OneHandCanted:
                if (R.U() < C.cantedRightRearShare) d.thetaDeg = R.TruncNormal(tm, ts, 90.0, 180.0);
                else d.thetaDeg = WrapDeg(180.0 + R.Uniform(0.0, 270.0));     // arc outside right-rear: 180° → 90° (counterclockwise)
                d.rM = R.TruncNormal(C.cantedRMean, C.cantedRSd, C.cantedRMin, C.cantedRMax);
                break;
            case Grip::Moving:
                d.thetaDeg = WrapDeg(R.Normal(C.movingThetaMean, C.movingThetaSd));
                d.rM = R.TruncNormal(C.movingRMean, C.movingRSd, C.movingRMin, C.movingRMax);
                break;
            default:
                if (g == Grip::MuzzleSlightlyDown) { tm -= C.slightDownShift; ts *= C.slightDownSdMul; }
                if (g == Grip::MuzzleDown) tm -= C.downShift;
                d.thetaDeg = WrapDeg(R.Normal(tm, ts));
                d.rM = R.TruncNormal(C.pistolRMean, C.pistolRSd, C.pistolRMin, C.pistolRMax);
                if (g == Grip::MuzzleSlightlyDown) d.rM *= C.slightDownRMul;
                if (g == Grip::CantLeft90) d.thetaDeg = WrapDeg(-d.thetaDeg);
                if (g == Grip::CantRight90) d.rM = R.Uniform(0.0, C.cantRightRMax);
                if (g == Grip::PushForward) d.pushM = R.Uniform(C.pushMin, C.pushMax);
                if (g == Grip::Loose) d.rM *= C.looseRMul;
                break;
            }
        }
    }
    if (ground == Ground::Water) { d.lost = true; d.ejected = false; }
    return d;
}

/** Drop point in firing-direction axes (forward, right; m). */
inline void DropOffset(const Drop& d, double& forwardM, double& rightM) {
    const double t = d.thetaDeg * kPi / 180.0;
    forwardM = d.rM * std::cos(t) + d.pushM;
    rightM = d.rM * std::sin(t);
}

/** Landing zone sector: θ [thMin, thMax] (thMax may exceed 180: wraps past -180), r [rMin, rMax]. */
struct Sector { double thMin, thMax, rMin, rMax; };

/** Possible landing zone of a casing in the scene (± zoneSigma SD for normal distributions, extremes for truncated ones). Empty: no casing drops. */
inline std::vector<Sector> Zone(const Constants& C, Weapon w, Grip g, bool magazine) {
    std::vector<Sector> z;
    const double k = C.zoneSigma;
    if (w == Weapon::Revolver || w == Weapon::Caseless) return z;
    if (w == Weapon::ManualAction) { z.push_back({-180.0, 180.0, 0.0, C.manualRMax}); return z; }
    if (w == Weapon::Rifle) { z.push_back({0.0, C.rifleSideMax, C.rifleRMin, C.rifleRMax}); return z; }
    if (!magazine) z.push_back({-180.0, 180.0, 0.0, C.noMagWellRMax});
    double tm = C.pistolThetaMean, ts = C.pistolThetaSd, rMin = C.pistolRMin, rMax = C.pistolRMax;
    switch (g) {
    case Grip::OneHandCanted: z.push_back({-180.0, 180.0, C.cantedRMin, C.cantedRMax}); return z;
    case Grip::Moving: z.push_back({C.movingThetaMean - k * C.movingThetaSd, C.movingThetaMean + k * C.movingThetaSd, C.movingRMin, C.movingRMax}); return z;
    case Grip::MuzzleSlightlyDown: tm -= C.slightDownShift; ts *= C.slightDownSdMul; rMin *= C.slightDownRMul; rMax *= C.slightDownRMul; break;
    case Grip::MuzzleDown: tm -= C.downShift; break;
    case Grip::CantRight90: rMin = 0.0; rMax = C.cantRightRMax; break;
    case Grip::PushForward: rMax += C.pushMax; break;     // push forward extends the zone forward (rough)
    case Grip::Loose: rMin *= C.looseRMul; rMax *= C.looseRMul; break;
    default: break;
    }
    if (g == Grip::CantLeft90) z.push_back({-(tm + k * ts), -(tm - k * ts), rMin, rMax});
    else z.push_back({tm - k * ts, tm + k * ts, rMin, rMax});
    return z;
}

/** Whether a point (θ, r relative to the firing direction) lies in the zone. */
inline bool InZone(const std::vector<Sector>& z, double thetaDeg, double rM) {
    for (const Sector& s : z) {
        if (rM < s.rMin || rM > s.rMax) continue;
        if (s.thMax - s.thMin >= 360.0) return true;
        double t = WrapDeg(thetaDeg);
        while (t < s.thMin) t += 360.0;
        if (t <= s.thMax) return true;
    }
    return false;
}

} // namespace casing

} // namespace wb
