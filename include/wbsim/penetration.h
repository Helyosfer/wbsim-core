// SPDX-License-Identifier: MIT
// wbsim/penetration.h — Penetration integrator: outputs (Result, StepRecord, BoneEvent, ...) and the Core class.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

#include "constants.h"
#include "projectile.h"
#include "tissue.h"

namespace wb {

// ---------------------------------------------------------------- output
struct StepRecord {
    Vec3 pos;          // position at end of step
    double s;          // path travelled in tissue (m)
    double v;          // velocity
    double psi;        // yaw (rad)
    double force;      // F (N) = dE/dx (J/m)
    double cavR;       // peak temporary cavity radius (m) — visual + stretch
    double crushA;     // projected area (m²) — permanent cavity cross-section
    int tissueId;
};

enum class EBoneEvent : uint8_t { Perforation, Embedded, Ricochet };

// Every bone contact produces an event. The entry/exit wound distinction is made by the caller/host application from the order.
struct BoneEvent {
    EBoneEvent kind = EBoneEvent::Perforation;
    Vec3 pos;                // point of arrival on the plate
    Vec3 normal;             // outward normal of the plate at the arrival surface (from the sampler)
    Vec3 exitPos;            // point of departure from the plate (Perforation)
    double incidence = 0;    // angle of incidence, from the normal (rad)
    double arrivalD = 0;     // defect diameter at the arrival surface (m): current projected size of the projectile
    double departureD = 0;   // defect diameter at the departure surface (bevel included)
    bool beveled = false;
    double vBefore = 0, vAfter = 0;
    double pathInBone = 0;   // path inside the plate (m); longer than the thickness for oblique shots
    double removedMass = 0;  // kg, truncated-cone volume × ρ
    int tissueId = 0;
};

// Bone fragment spawn record, visual only. A 2024 study: fragments lack the energy to open their own wound channel.
struct FragmentSpawn { Vec3 pos, vel; double mass; bool large; };

// Projectile state: carried from one target to the next (multi-target support). In air, velocity, mass, yaw and
// shape do not change (ESTIMATE: no exterior ballistics; 9 mm FMJ over 4 m loses ~0.7% velocity nose-forward, ~4% side-on, docs/MODEL.md).
// Expansion is permanent plastic deformation: the decision made at first impact (expArmed) and the opening path (expS) are carried over.
struct CarryState {
    bool valid = false;
    double v = 0, m = 0, psi = 0, D = 0, expanded = 1.0, expS = 0, cdMul = 1.0;
    ENose nose = ENose::Round;
    bool fragmented = false, expArmed = false;
};

// A continuous piece in tissue (from entry wound to exit wound). More than one if the projectile leaves the body and re-enters.
struct Segment {
    Vec3 entry, exit;
    double sIn = 0, sOut = 0;   // path position in tissue (m)
    double vIn = 0, vOut = 0;
    bool exited = false;        // false: projectile stopped in this segment (or safety limit)
};

struct Result {
    double depth = 0, E0 = 0, Eend = 0, mEnd = 0, vEnd = 0;
    double maxCavD = 0, sMaxCav = 0, maxYaw = 0, crushVol = 0;
    double theta = 0;            // total direction deviation (rad)
    bool fragmented = false, exited = false;
    double expanded = 1.0;
    Vec3 endPos, endDir;
    std::vector<StepRecord> steps;   // filled if recordEvery > 0
    std::vector<double> energyByTissue; // tissueId → deposited energy (J)
    std::vector<double> maxForceByTissue; // tissueId → peak dE/dx (N = J/m)
    std::vector<double> pathByTissue;     // m
    std::vector<double> crushVolByTissue; // m³ (permanent cavity)
    std::vector<double> stretchVolByTissue; // m³ (volume killed by temporary-cavity stretch, outside the crush zone)
    std::vector<double> firstSByTissue, lastSByTissue; // first/last path position in tissue (m), for depth estimation
    std::vector<BoneEvent> boneEvents;
    std::vector<FragmentSpawn> fragments;
    std::vector<Segment> segments;   // at least one segment; more than one on re-entry
    CarryState endState;             // for the next target (Options::carry)
};

// Tissue at the position and the outward normal of the nearest surface of that region. t = nullptr: outside tissue (exit).
// If normal is the zero vector, the incidence angle is taken as 0.
// confineR > 0: largest radius (m) the temporary cavity can open to at this point, e.g. in brain the distance to the inner skull wall
// (confined space, Karger 1995: the cavity stays small in a closed skull). 0 = no limit (open gelatin, layered phantom).
// Geometric upper bound only; no additional reduction factor (no numerical data, docs/MODEL.md).
struct Sample { const TissueParams* t = nullptr; Vec3 normal; double confineR = 0.0; };
using TissueSampler = std::function<Sample(const Vec3& pos)>;

struct Options {
    double dx = 2.5e-4;          // 0.25 mm
    double maxLen = 2.0;         // safety limit
    int recordEvery = 0;         // one StepRecord every N steps (0 = do not record)
    double yawAzimuth = 0.0;     // azimuth φ of the yaw plane (rad), [0,2π) in MC
    double fragRoll = -1.0;      // [0,1) random number; if <0, deterministic (p ≥ 0.5)
    int maxTissueId = 64;        // size of the per-tissue arrays in Result; tissues with id outside [0, maxTissueId) are not booked
    std::function<double()> rng; // [0,1) generator; if empty, bone yaw kick is 0 and the bevel ratio is the geometric mean
    // Re-entry: when the projectile exits into air, tissue is searched for along the same line up to this distance (m); if found,
    // penetration continues from there (e.g. arm → torso). 0: previous behaviour, stop at first exit into air. A search limit, not a physical constant.
    // In air, velocity, direction and yaw are constant (ESTIMATE, docs/MODEL.md).
    double maxAirGap = 0.0;
    double airProbe = 2e-3;      // search step (m); the boundary found is refined by bisection
    const CarryState* carry = nullptr; // next target: the previous target's Result::endState (if absent, starts from the preset)
};

// ---------------------------------------------------------------- core
class Core {
public:
    Constants K;

    double NoseCd(ENose n) const {
        switch (n) {
            case ENose::Sphere: return K.cdSphere;
            case ENose::Round: return K.cdRound;
            case ENose::Flat: return K.cdFlat;
            case ENose::Spitzer: return K.cdSpitzer;
            default: return K.cdHP;
        }
    }

    // Effective area and Cd as functions of ψ: 0° nose, 90° side, 180° base.
    void Aero(const ProjectileParams& b, double psi, double D, ENose nose, double& A, double& Cd) const {
        const double Af = kPi * 0.25 * D * D;
        if (nose == ENose::Sphere) { A = Af; Cd = K.cdSphere; return; }
        const double As = D * b.L * K.sideAreaFactor;
        const double s = std::fabs(std::sin(psi)), c = std::cos(psi);
        A = Af * std::fabs(c) + As * s;
        const double cdEnd = c >= 0 ? NoseCd(nose) : K.cdBase;
        Cd = cdEnd * c * c + K.cdSide * s * s;
    }

    // Logistic fragmentation probability (design-dependent v50).
    static double FragProbability(const ProjectileParams& b) {
        if (!b.frag.enabled) return 0.0;
        return 1.0 / (1.0 + std::exp(-(b.v - b.frag.v50) / b.frag.width));
    }

    Result Penetrate(const ProjectileParams& b, const TissueSampler& sample,
                     Vec3 entry, Vec3 dir, const Options& o = {}) const {
        Result R;
        R.energyByTissue.assign(o.maxTissueId, 0.0);
        R.maxForceByTissue.assign(o.maxTissueId, 0.0);
        R.pathByTissue.assign(o.maxTissueId, 0.0);
        R.crushVolByTissue.assign(o.maxTissueId, 0.0);
        R.stretchVolByTissue.assign(o.maxTissueId, 0.0);
        R.firstSByTissue.assign(o.maxTissueId, -1.0);
        R.lastSByTissue.assign(o.maxTissueId, -1.0);
        dir = dir.Norm();
        // Yaw plane: unit vector perpendicular to dir, rotated by azimuth φ (lateral deflection direction).
        Vec3 up = std::fabs(dir.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
        Vec3 e1 = dir.Cross(up).Norm(), e2 = dir.Cross(e1).Norm();
        Vec3 lat = (e1 * std::cos(o.yawAzimuth) + e2 * std::sin(o.yawAzimuth)).Norm();

        const CarryState* cs = (o.carry && o.carry->valid) ? o.carry : nullptr;
        double v = cs ? cs->v : b.v, m = cs ? cs->m : b.m, D = cs ? cs->D : b.d, s = 0;
        const double psiStart = cs ? cs->psi : b.psi0;
        double psi = psiStart, tanHalf = std::tan(0.5 * psi);
        ENose nose = cs ? cs->nose : b.nose;
        double cdMul = cs ? cs->cdMul : 1.0, expanded = cs ? cs->expanded : 1.0;
        // The expansion decision is made at the first impact velocity and carried over; the opening path continues from the previous target.
        const bool expArmed = cs ? cs->expArmed : (b.hasExp && b.v >= b.exp.vMin);
        const double sExp0 = cs ? cs->expS : 0.0;
        const double pFrag = FragProbability(b);
        const bool willFrag = b.frag.enabled && (o.fragRoll >= 0 ? o.fragRoll < pFrag : pFrag >= 0.5);
        if (cs) R.fragmented = cs->fragmented;
        R.E0 = 0.5 * m * v * v;
        Segment seg; seg.entry = entry; seg.vIn = v;
        Vec3 pos = entry, prevPos = entry;
        int step = 0;
        const TissueParams* prevT = nullptr;
        BoneEvent cur;           // open bone event (while inside the plate)
        bool inBone = false;
        int ricochets = 0;       // infinite-loop guard
        auto R01 = [&o]() { return o.rng ? o.rng() : -1.0; };
        // Per-step yaw growth factor e^(dx/Lg_eff) depends only on the tissue; cached while the tissue is unchanged
        // (same expression, so the result is bit-identical to evaluating it every step).
        const TissueParams* yawT = nullptr;
        double yawGrow = 1.0;
        if (o.recordEvery > 0) {
            // Reserve the trace for the whole run (capped, so a large maxLen does not allocate up front).
            const double nSteps = o.maxLen / o.dx / o.recordEvery + 1.0;
            R.steps.reserve(static_cast<size_t>(std::fmin(nSteps, 16384.0)));
        }

        auto finishBone = [&](const Vec3& at) {
            double Ab, Cdb; Aero(b, psi, D, nose, Ab, Cdb);
            const double w = std::sqrt(4.0 * Ab / kPi);
            double ratio = 1.0;
            // Perforations other than the first in the shot (exit and later) are bevelled with a probability
            bool firstPerf = true;
            for (const BoneEvent& ev : R.boneEvents) if (ev.kind == EBoneEvent::Perforation) { firstPerf = false; break; }
            if (cur.beveled && !firstPerf) { const double rb = R01(); if (rb >= 0 && rb > K.exitBevelProb) cur.beveled = false; }
            if (cur.beveled) {
                const double r = R01();
                double z = 0.0; // no rng: geometric mean
                if (r >= 0) { const double r2 = R01(); z = std::sqrt(-2.0 * std::log(std::fmax(r, 1e-12))) * std::cos(2.0 * kPi * r2); }
                ratio = std::fmax(1.0, std::exp(K.bevelLogMu + K.bevelLogSd * z));
            }
            cur.departureD = std::fmax(w, cur.arrivalD) * std::sqrt(ratio);
            cur.vAfter = v; cur.exitPos = at;
            const double tb = cur.pathInBone, Da = cur.arrivalD, Dd = cur.departureD;
            const double vol = kPi / 12.0 * tb * (Da * Da + Da * Dd + Dd * Dd);
            cur.removedMass = (prevT ? prevT->rho : 1800.0) * vol;
            R.boneEvents.push_back(cur);
            // Fragments: large ones roughly perpendicular to the plate (−n), small ones along the projectile path (2024 angled-shot study)
            const Vec3 nIn = (cur.normal.Len() > 0 ? cur.normal * -1.0 : dir).Norm();
            auto jitter = [&](const Vec3& base, double spread) {
                const double r1 = R01(), r2 = R01();
                if (r1 < 0) return base;
                const Vec3 u = base.Cross(std::fabs(base.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}).Norm(), u2 = base.Cross(u);
                const double ang = 2.0 * kPi * r1, c = spread * std::sqrt(r2);
                return (base + u * (c * std::cos(ang)) + u2 * (c * std::sin(ang))).Norm();
            };
            const double mL = cur.removedMass * K.fragLargeMassShare, mS = cur.removedMass - mL;
            for (int i = 0; i < K.fragLargeCount; ++i)
                R.fragments.push_back({at, jitter(nIn, 0.35) * (K.fragLargeSpeed * v), mL / K.fragLargeCount, true});
            for (int i = 0; i < K.fragSmallCount; ++i)
                R.fragments.push_back({at, jitter(dir, 0.25) * (K.fragSmallSpeed * v), mS / K.fragSmallCount, false});
            inBone = false;
        };

        // Half-step tolerance: s accumulates o.dx, so after N steps it can sit a rounding error below N·dx = maxLen,
        // which used to cost one extra step (a 30 cm run took 1201 steps of 0.25 mm). The run now covers maxLen
        // rounded to the nearest whole step.
        while (v > 1.0 && s < o.maxLen - 0.5 * o.dx) {
            const Sample S = sample(pos);
            const TissueParams* T = S.t;
            if (inBone && T != prevT) finishBone(pos);
            if (!T) {
                seg.exit = pos; seg.sOut = s; seg.vOut = v; seg.exited = true;
                R.segments.push_back(seg);
                // Re-entry: search for tissue along the same line (velocity, direction, yaw constant in air; ESTIMATE)
                double hit = -1.0;
                for (double g = o.airProbe; o.maxAirGap > 0.0 && g <= o.maxAirGap + 1e-12; g += o.airProbe)
                    if (sample(pos + dir * g).t) { hit = g; break; }
                if (hit < 0.0) { R.exited = true; break; }
                double lo = hit - o.airProbe, hi = hit;
                for (int i = 0; i < 12; ++i) { const double mid = 0.5 * (lo + hi); (sample(pos + dir * mid).t ? hi : lo) = mid; }
                pos = pos + dir * hi; prevPos = pos;
                prevT = nullptr;                      // new entry: skin threshold applies again
                seg = Segment{}; seg.entry = pos; seg.sIn = s; seg.vIn = v;
                continue;
            }

            // Entering a new region: skin threshold / fracture initiation in bone, ricochet check in bone
            if (T != prevT && (T->entryEnergyDensity > 0.0 || T->bone)) {
                double A0, Cd0; Aero(b, psi, D, nose, A0, Cd0);
                const double nLen = S.normal.Len();
                const Vec3 n = nLen > 0 ? S.normal * (1.0 / nLen) : Vec3{};
                const double cosI = nLen > 0 ? std::fmin(1.0, std::fabs(dir.Dot(n))) : 1.0;
                const double Ecost = T->entryEnergyDensity * A0;
                const double E = 0.5 * m * v * v;
                if (T->bone) {
                    cur = BoneEvent{}; cur.pos = pos; cur.normal = n; cur.incidence = std::acos(cosI);
                    cur.arrivalD = std::sqrt(4.0 * A0 / kPi); cur.beveled = T->bevels; cur.vBefore = v; cur.tissueId = T->id;
                    // Ricochet criterion (ESTIMATE): if the energy of the normal velocity component is not enough to initiate fracture
                    if (nLen > 0 && ricochets < 3 && 0.5 * m * (v * cosI) * (v * cosI) < Ecost && E >= Ecost) {
                        ++ricochets;
                        cur.kind = EBoneEvent::Ricochet;
                        dir = (dir - n * (2.0 * dir.Dot(n))).Norm();
                        v = v * std::sqrt(std::fmax(0.0, 1.0 - cosI * cosI)); // normal component is lost
                        cur.vAfter = v; cur.exitPos = prevPos;
                        R.boneEvents.push_back(cur);
                        lat = (lat - dir * lat.Dot(dir)).Norm();
                        pos = prevPos;
                        // If the arrival point is already inside the plate (the shot starts on its surface, or the
                        // re-entry search placed it just inside), leave along the reflected direction; otherwise
                        // the next sample finds the same plate and the ricochet test repeats on the spot.
                        for (int k = 0; k < 64 && sample(pos).t == T; ++k) pos = pos + dir * o.dx;
                        continue;
                    }
                }
                if (E <= Ecost) {
                    if (T->bone) { cur.kind = EBoneEvent::Embedded; cur.vAfter = 0; cur.exitPos = pos; R.boneEvents.push_back(cur); }
                    if (T->id >= 0 && T->id < o.maxTissueId) R.energyByTissue[T->id] += E;
                    v = 0; prevT = T; break;
                }
                if (T->id >= 0 && T->id < o.maxTissueId) R.energyByTissue[T->id] += Ecost;
                v = std::sqrt(2.0 * (E - Ecost) / m);
                if (T->bone) {
                    inBone = true;
                    const double r = R01();
                    if (r >= 0 && std::isfinite(b.yawLen)) { psi = std::fmin(kPi - 1e-6, psi + K.boneYawKickMax * r); tanHalf = std::tan(0.5 * psi); }
                }
            }
            prevT = T;

            // Expansion (if impact velocity is above vMin, linear opening over len)
            if (b.hasExp && expArmed && expanded < b.exp.ratio) {
                expanded = std::fmin(b.exp.ratio, std::fmax(expanded, 1.0 + (b.exp.ratio - 1.0) * ((sExp0 + s) / b.exp.len)));
                D = b.d * expanded; nose = ENose::HollowPoint;
            }
            if (willFrag && !R.fragmented && psi > K.fragYaw) {
                R.fragmented = true; m *= (1.0 - b.frag.massLoss); cdMul = b.frag.cdMul;
            }

            double A, Cd;
            Aero(b, psi, D, nose, A, Cd);
            const double F = A * (0.5 * T->rho * Cd * cdMul * v * v + T->sigma);
            const double E = 0.5 * m * v * v;
            const double dE = std::fmin(E, F * o.dx);
            const double vNew = std::sqrt(std::fmax(0.0, 2.0 * (E - dE) / m));
            double cavR = T->bone ? 0.0 : std::sqrt(F / (kPi * K.pCav)); // no cavity in bone (rigid)
            if (S.confineR > 0.0 && cavR > S.confineR) cavR = S.confineR;   // confined space
            if (cavR > R.maxCavD * 0.5) { R.maxCavD = 2.0 * cavR; R.sMaxCav = s; }
            R.crushVol += A * o.dx;
            if (T->id >= 0 && T->id < o.maxTissueId) {
                R.energyByTissue[T->id] += dE;
                R.maxForceByTissue[T->id] = std::fmax(R.maxForceByTissue[T->id], F);
                R.pathByTissue[T->id] += o.dx;
                R.crushVolByTissue[T->id] += A * o.dx;
                if (R.firstSByTissue[T->id] < 0) R.firstSByTissue[T->id] = s;
                R.lastSByTissue[T->id] = s + o.dx;
                // Stretch damage: when a cylindrical cavity opens to R, tissue at r0 moves to r = √(r0² + R²),
                // circumferential strain ε = √(1 + R²/r0²) − 1. The region with ε ≥ ε_tol is r0 ≤ R / √((1+ε_tol)² − 1).
                if (T->failStrain > 0.0 && cavR > T->cavTolRadius) {
                    const double q = (1.0 + T->failStrain) * (1.0 + T->failStrain) - 1.0;
                    const double Reff = std::sqrt(cavR * cavR - T->cavTolRadius * T->cavTolRadius);
                    const double rs = Reff / std::sqrt(q);
                    const double a2 = A / kPi;
                    if (rs * rs > a2) R.stretchVolByTissue[T->id] += kPi * (rs * rs - a2) * o.dx;
                }
            }
            if (inBone) cur.pathInBone += o.dx;

            // Lateral deflection: lift in the yaw plane ∝ F·sin(2ψ)/2 (not applied in bone)
            const double dTheta = T->bone ? 0.0 : K.kLift * F * std::sin(2.0 * psi) * 0.5 / (m * std::fmax(v, 1.0) * std::fmax(v, 1.0)) * o.dx;
            R.theta += dTheta;
            prevPos = pos;
            pos = pos + dir * o.dx;
            dir = (dir * std::cos(dTheta) + lat * std::sin(dTheta)).Norm();
            lat = (lat - dir * lat.Dot(dir)).Norm();

            // Yaw: dψ/ds = sin ψ / Lg_eff → tan(ψ/2) is multiplied by e^(dx/Lg_eff) each step.
            // Lg_eff = Lg·(ρ_ref/ρ): tips over more slowly in low-density tissue (lung). ESTIMATE. Does not grow in bone.
            if (std::isfinite(b.yawLen) && !T->bone) {
                if (T != yawT) {
                    const double LgEff = b.yawLen * (K.rhoRef / std::fmax(T->rho, 1.0));
                    yawGrow = std::exp(o.dx / LgEff);
                    yawT = T;
                }
                tanHalf *= yawGrow;
                psi = 2.0 * std::atan(tanHalf);
            }
            if (psi > R.maxYaw) R.maxYaw = psi;

            v = vNew; s += o.dx; ++step;
            if (o.recordEvery > 0 && step % o.recordEvery == 0)
                R.steps.push_back({pos, s, v, psi, F, cavR, A, T->id});
        }
        if (inBone) { cur.kind = EBoneEvent::Embedded; cur.vAfter = 0; cur.exitPos = pos; R.boneEvents.push_back(cur); }
        R.maxYaw = std::fmax(R.maxYaw, psiStart);
        R.depth = s; R.vEnd = v; R.mEnd = m; R.Eend = 0.5 * m * v * v;
        R.expanded = expanded; R.endPos = pos; R.endDir = dir;
        if (!R.exited) { seg.exit = pos; seg.sOut = s; seg.vOut = v; seg.exited = false; R.segments.push_back(seg); }
        CarryState& es = R.endState;
        es.valid = true; es.v = v; es.m = m; es.psi = psi; es.D = D; es.expanded = expanded; es.expS = sExp0 + s;
        es.cdMul = cdMul; es.nose = nose; es.fragmented = R.fragmented; es.expArmed = expArmed;
        return R;
    }

    // Convenience wrappers for homogeneous tissue (for calibration tests)
    Result PenetrateHomogeneous(const ProjectileParams& b, const TissueParams& t, double maxLen = 2.0, double dx = 2.5e-4) const {
        Options o; o.maxLen = maxLen; o.dx = dx;
        return Penetrate(b, [&t](const Vec3&) { return Sample{&t, {}}; }, {0, 0, 0}, {1, 0, 0}, o);
    }
    double EnergyIn(const ProjectileParams& b, double L, const TissueParams& t) const {
        Result r = PenetrateHomogeneous(b, t, L);
        return r.E0 - r.Eend;
    }
    double DeflectionAt(const ProjectileParams& b, double L, const TissueParams& t) const {
        return PenetrateHomogeneous(b, t, L).theta;
    }
};

} // namespace wb
