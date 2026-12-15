// SPDX-License-Identifier: MIT
// wbsim/input_check.h — Validation of input parameters, without exceptions.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
//
// The integrator trusts its inputs (it is called millions of times in Monte Carlo runs). Hosts that take
// parameters from users or files should check them first:
//
//   std::vector<wb::Issue> issues = wb::CheckProjectile(p);
//   wb::Append(issues, wb::CheckTissue(t));
//   if (wb::HasErrors(issues)) { for (auto& i : issues) puts(wb::Format(i).c_str()); return; }
//
// Errors are inputs the model cannot integrate meaningfully (negative mass, zero step, NaN). Warnings are inputs
// that are valid but outside the range the model was calibrated and validated for (docs/PARAMETERS.md).
#pragma once

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "constants.h"
#include "penetration.h"
#include "projectile.h"
#include "tissue.h"

namespace wb {

enum class Severity { Warning, Error };

struct Issue {
    Severity severity = Severity::Error;
    std::string field;    // dotted path of the parameter, e.g. "projectile.exp.ratio"
    std::string message;  // what is wrong and the accepted range, with units
    double value = 0.0;   // offending value (NaN for non-numeric issues)
};

inline bool HasErrors(const std::vector<Issue>& v) {
    for (const Issue& i : v)
        if (i.severity == Severity::Error) return true;
    return false;
}

inline void Append(std::vector<Issue>& to, const std::vector<Issue>& from) { to.insert(to.end(), from.begin(), from.end()); }

inline std::string Format(const Issue& i) {
    std::string s = i.severity == Severity::Error ? "error: " : "warning: ";
    s += i.field + ": " + i.message;
    if (!std::isnan(i.value)) {
        char buf[64];
        std::snprintf(buf, sizeof buf, " (got %g)", i.value);
        s += buf;
    }
    return s;
}

namespace detail {
struct Checker {
    std::string prefix;
    std::vector<Issue> out;
    void Add(Severity s, const char* field, const char* msg, double v) { out.push_back({s, prefix + field, msg, v}); }
    void Error(const char* field, const char* msg, double v) { Add(Severity::Error, field, msg, v); }
    void Warn(const char* field, const char* msg, double v) { Add(Severity::Warning, field, msg, v); }
    // Finite and strictly positive.
    void Positive(const char* field, double v, const char* unit) {
        if (!std::isfinite(v) || v <= 0.0) Error(field, (std::string("must be finite and > 0 ") + unit).c_str(), v);
    }
    // Finite and >= 0.
    void NonNegative(const char* field, double v, const char* unit) {
        if (!std::isfinite(v) || v < 0.0) Error(field, (std::string("must be finite and >= 0 ") + unit).c_str(), v);
    }
    void Fraction(const char* field, double v) {
        if (!(v >= 0.0 && v <= 1.0)) Error(field, "must be in [0, 1]", v);
    }
};
}  // namespace detail

/** Projectile parameters. Ranges for warnings: the presets span 4.5–11.5 mm, 0.4–15 g and 150–960 m/s. */
inline std::vector<Issue> CheckProjectile(const ProjectileParams& p, const std::string& prefix = "projectile.") {
    detail::Checker c{prefix, {}};
    c.Positive("d", p.d, "m (diameter)");
    c.Positive("m", p.m, "kg (mass)");
    c.Positive("L", p.L, "m (length)");
    if (!std::isfinite(p.v) || p.v < 0.0) c.Error("v", "must be finite and >= 0 m/s", p.v);
    if (!(p.psi0 >= 0.0 && p.psi0 < kPi)) c.Error("psi0", "entry yaw must be in [0, pi) rad", p.psi0);
    if (!(p.yawLen > 0.0)) c.Error("yawLen", "yaw length must be > 0 m (kNoYaw = never yaws)", p.yawLen);
    const int nose = static_cast<int>(p.nose);
    if (nose < 0 || nose > static_cast<int>(ENose::Spitzer)) c.Error("nose", "unknown nose shape", nose);
    if (p.hasExp) {
        if (!(std::isfinite(p.exp.ratio) && p.exp.ratio >= 1.0)) c.Error("exp.ratio", "expansion ratio must be >= 1", p.exp.ratio);
        c.NonNegative("exp.vMin", p.exp.vMin, "m/s");
        c.Positive("exp.len", p.exp.len, "m (opening path)");
        if (p.exp.ratio > 3.0) c.Warn("exp.ratio", "expansion beyond 3x calibre is outside published data", p.exp.ratio);
    }
    if (p.frag.enabled) {
        c.Positive("frag.width", p.frag.width, "m/s (logistic width)");
        if (!(p.frag.massLoss >= 0.0 && p.frag.massLoss < 1.0)) c.Error("frag.massLoss", "must be in [0, 1)", p.frag.massLoss);
        c.Positive("frag.cdMul", p.frag.cdMul, "(drag multiplier)");
        if (!std::isfinite(p.frag.v50)) c.Error("frag.v50", "must be finite m/s", p.frag.v50);
    }
    // Warnings: valid, but outside what the presets and the validation data cover.
    if (std::isfinite(p.v) && p.v > 1200.0) c.Warn("v", "above 1200 m/s: no validation data", p.v);
    if (std::isfinite(p.d) && (p.d < 2e-3 || p.d > 20e-3)) c.Warn("d", "outside 2-20 mm: no validation data", p.d);
    if (std::isfinite(p.L) && std::isfinite(p.d) && p.d > 0 && p.L < 0.5 * p.d)
        c.Warn("L", "shorter than half the diameter: side-on area model is not meant for discs", p.L);
    if (p.psi0 > Rad(15.0) && p.psi0 < kPi) c.Warn("psi0", "entry yaw above 15 deg: published entry yaw is 1-3 deg", p.psi0);
    return c.out;
}

/** Tissue parameters. */
inline std::vector<Issue> CheckTissue(const TissueParams& t, const std::string& prefix = "tissue.") {
    detail::Checker c{prefix, {}};
    if (!t.name) c.Error("name", "must not be null", std::nan(""));
    c.Positive("rho", t.rho, "kg/m^3 (density)");
    c.NonNegative("sigma", t.sigma, "Pa (strength)");
    c.NonNegative("entryEnergyDensity", t.entryEnergyDensity, "J/m^2");
    c.NonNegative("failStrain", t.failStrain, "(strain)");
    c.NonNegative("cavTolRadius", t.cavTolRadius, "m");
    c.NonNegative("organMass", t.organMass, "kg");
    c.NonNegative("bloodFlow", t.bloodFlow, "m^3/s");
    c.NonNegative("lumenDiameter", t.lumenDiameter, "m");
    if (t.aast > 3) c.Error("aast", "AAST organ scale must be 0 (none), 1 (liver), 2 (spleen) or 3 (kidney)", t.aast);
    if (t.aast != 0 && !(t.organMass > 0.0)) c.Error("organMass", "an AAST organ needs its mass (> 0 kg)", t.organMass);
    if (t.id < 0) c.Warn("id", "negative id: energy and path are not booked per tissue", t.id);
    if (t.bone && !(t.entryEnergyDensity > 0.0))
        c.Warn("entryEnergyDensity", "bone without a fracture-initiation energy never ricochets or embeds", t.entryEnergyDensity);
    if (std::isfinite(t.rho) && t.rho > 3000.0) c.Warn("rho", "denser than bone (3000 kg/m^3): not a tissue", t.rho);
    if (t.cavTolRadius > 0.1) c.Warn("cavTolRadius", "above 10 cm: larger than any temporary cavity", t.cavTolRadius);
    return c.out;
}

/** Integration options. */
inline std::vector<Issue> CheckOptions(const Options& o, const std::string& prefix = "options.") {
    detail::Checker c{prefix, {}};
    c.Positive("dx", o.dx, "m (step)");
    c.Positive("maxLen", o.maxLen, "m (length limit)");
    if (std::isfinite(o.dx) && std::isfinite(o.maxLen) && o.dx > 0 && o.dx > o.maxLen)
        c.Error("dx", "step must not exceed maxLen", o.dx);
    if (o.recordEvery < 0) c.Error("recordEvery", "must be >= 0 (0 = no trace)", o.recordEvery);
    if (o.maxTissueId < 0) c.Error("maxTissueId", "must be >= 0", o.maxTissueId);
    c.NonNegative("maxAirGap", o.maxAirGap, "m");
    if (o.maxAirGap > 0.0) c.Positive("airProbe", o.airProbe, "m (air search step)");
    if (!std::isfinite(o.yawAzimuth)) c.Error("yawAzimuth", "must be finite rad", o.yawAzimuth);
    if (!(o.fragRoll < 1.0)) c.Error("fragRoll", "must be < 1 (negative = deterministic)", o.fragRoll);
    if (o.carry && o.carry->valid) {
        c.NonNegative("carry.v", o.carry->v, "m/s");
        c.Positive("carry.m", o.carry->m, "kg");
        c.Positive("carry.D", o.carry->D, "m");
    }
    if (std::isfinite(o.dx) && o.dx > 2e-3)
        c.Warn("dx", "step above 2 mm: results converge to < 0.5 % only near the default 0.25 mm (docs/VALIDATION.md)", o.dx);
    if (o.recordEvery > 0 && std::isfinite(o.dx) && o.dx > 0 && std::isfinite(o.maxLen) &&
        o.maxLen / o.dx / o.recordEvery > 1e7)
        c.Warn("recordEvery", "trace would exceed 10 million records", o.recordEvery);
    return c.out;
}

/** Calibration constants (when a host overrides Core::K). */
inline std::vector<Issue> CheckConstants(const Constants& K, const std::string& prefix = "constants.") {
    detail::Checker c{prefix, {}};
    c.Positive("cdSphere", K.cdSphere, "");
    c.Positive("cdRound", K.cdRound, "");
    c.Positive("cdFlat", K.cdFlat, "");
    c.Positive("cdSpitzer", K.cdSpitzer, "");
    c.Positive("cdHP", K.cdHP, "");
    c.Positive("cdSide", K.cdSide, "");
    c.Positive("cdBase", K.cdBase, "");
    c.Positive("pCav", K.pCav, "Pa");
    c.NonNegative("kLift", K.kLift, "");
    c.Positive("rhoRef", K.rhoRef, "kg/m^3");
    c.Positive("sideAreaFactor", K.sideAreaFactor, "");
    if (!(K.fragYaw > 0.0 && K.fragYaw < kPi)) c.Error("fragYaw", "must be in (0, pi) rad", K.fragYaw);
    c.NonNegative("boneYawKickMax", K.boneYawKickMax, "rad");
    c.Fraction("exitBevelProb", K.exitBevelProb);
    c.NonNegative("bevelLogSd", K.bevelLogSd, "");
    if (K.fragLargeCount < 0) c.Error("fragLargeCount", "must be >= 0", K.fragLargeCount);
    if (K.fragSmallCount < 0) c.Error("fragSmallCount", "must be >= 0", K.fragSmallCount);
    c.Fraction("fragLargeMassShare", K.fragLargeMassShare);
    c.NonNegative("fragLargeSpeed", K.fragLargeSpeed, "");
    c.NonNegative("fragSmallSpeed", K.fragSmallSpeed, "");
    c.NonNegative("icpWallPerJ", K.icpWallPerJ, "Pa/J");
    c.Positive("pIndirect50", K.pIndirect50, "Pa");
    c.Positive("pExplosive50", K.pExplosive50, "Pa");
    c.Positive("pLogWidth", K.pLogWidth, "");
    c.Positive("radialRefEnergy", K.radialRefEnergy, "J");
    c.NonNegative("devitPerJ", K.devitPerJ, "kg/J");
    c.Fraction("cavityShareMuscle", K.cavityShareMuscle);
    return c.out;
}

/** Result of a checked run: if `issues` has errors, `result` is default-constructed and nothing was integrated. */
struct CheckedResult {
    Result result;
    std::vector<Issue> issues;
    bool ok = false;
};

/** Checks the projectile, the options and the core constants, then integrates. Tissues come from the sampler and
 *  are not known in advance: check them with CheckTissue when they are built. */
inline CheckedResult PenetrateChecked(const Core& core, const ProjectileParams& p, const TissueSampler& sample,
                                      const Vec3& entry, const Vec3& dir, const Options& o = {}) {
    CheckedResult r;
    r.issues = CheckProjectile(p);
    Append(r.issues, CheckOptions(o));
    Append(r.issues, CheckConstants(core.K));
    if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z) || dir.Len() <= 0.0)
        r.issues.push_back({Severity::Error, "dir", "direction must be a finite, non-zero vector", std::nan("")});
    if (!std::isfinite(entry.x) || !std::isfinite(entry.y) || !std::isfinite(entry.z))
        r.issues.push_back({Severity::Error, "entry", "entry point must be finite", std::nan("")});
    if (!sample) r.issues.push_back({Severity::Error, "sample", "tissue sampler is empty", std::nan("")});
    if (HasErrors(r.issues)) return r;
    r.result = core.Penetrate(p, sample, entry, dir, o);
    r.ok = true;
    return r;
}

}  // namespace wb
