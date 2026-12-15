// SPDX-License-Identifier: MIT
// wbsim/forensics/range_of_fire.h — Range-of-fire class and visible findings.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "casing.h"

namespace wb {

// Range-of-fire class and visible findings (docs/REFERENCES.md). d: muzzle – skin (cm).
namespace rof {

enum class Weapon { Pistol, Revolver, Rifle, None };   // None: caseless/air gun (no soot and powder model)
enum class Powder { Flake, FlattenedBall, Ball };
enum class Barrel { Short, Medium, Long };
enum class Region { Body, HairyScalp, Palm };
enum class Cls { Contact, NearContact, Close, Intermediate, Distant };

// Visible findings (bit mask)
enum Feature : unsigned {
    Burn = 1u << 0,           // wound margin burned, blackened
    TrackSoot = 1u << 1,      // soot and powder inside the track
    MuzzleImprint = 1u << 2,  // muzzle imprint
    WideSoot = 1u << 3,       // wide dark soot and burn zone (loose / near contact)
    Soot = 1u << 4,           // soot halo
    Stipple = 1u << 5,        // powder tattooing (stippling)
    AbrasionRing = 1u << 6,   // abrasion ring
    LooseGrains = 1u << 7,    // loose powder grain (does not tattoo)
    ClothingSoot = 1u << 8,   // soot on clothing
    HairResidue = 1u << 9,    // residue in hair ("take a hair sample")
    EmbeddedGrains = 1u << 10 // palm / sole: embedded grains
};

struct Constants {
    // Upper limit of loose / near contact 1 cm. SOURCE [K8] pp. 62, 117 (pistol; transfer to rifle ESTIMATE).
    double nearContactMaxCm = 1.0;
    // Tight contact is defined as d = 0; to absorb rounding in scenario geometry, up to 0.3 cm counts as contact (ESTIMATE, data margin only).
    double contactTolCm = 0.3;
    // Soot threshold (top of close class): pistol 20 cm (intersection of source ranges, choice ESTIMATE: [K8] p. 65, [K10] p. 93,
    // [KM13], [KM17]); revolver 25 cm SOURCE [K8] p. 65, [KM17]; rifle 30 cm SOURCE [KM11], [KM25].
    double sootPistolCm = 20.0, sootRevolverCm = 25.0, sootRifleCm = 30.0;
    // Barrel modifier (soot threshold only): short −5, long +5 cm. SOURCE [K8] p. 65.
    double barrelShiftCm = 5.0;
    // Tattooing threshold D (top of intermediate class): flake 60, flattened ball 90, ball 105 cm SOURCE [K8] p. 120 Table 5.1, p. 126;
    // rifle 90 cm SOURCE [KM11], [KM15], [KM25].
    double stippleFlakeCm = 60.0, stippleFlatBallCm = 90.0, stippleBallCm = 105.0, stippleRifleCm = 90.0;
    // Distinct muzzle imprint in tight contact on the head 83% SOURCE [KM24] pp. 4–5; same rate on the trunk ESTIMATE.
    double imprintShare = 0.83;
    // Distant shot with d ≤ 6 m: 0–3 loose grains: distance SOURCE [K8] pp. 122–123, [K10] p. 90; 0–3 and 6 m ESTIMATE.
    double looseGrainMaxCm = 600.0; int looseGrainMax = 3;
    // Soot halo diameter (pistol): d ≤ 2 cm: 2 cm; 2–3 cm: 2 → 9 cm; 3 cm – threshold: 9 → 0 cm (linear). Trend SOURCE [K8]
    // p. 66; 9 cm at 3 cm SOURCE [KM17] (fabric); 2 cm onset and linearity ESTIMATE.
    double sootCoreCm = 2.0, sootPeakAtCm = 3.0, sootPeakPistolCm = 9.0;
    // Revolver: 10 cm at 3 cm, 2 cm at 15 cm, 0 at threshold SOURCE [KM17]; intermediate value ESTIMATE.
    double sootPeakRevolverCm = 10.0, sootRevolverKneeAtCm = 15.0, sootRevolverKneeCm = 2.0;
    // Rifle: pistol rule, distance axis × 1.5 (ESTIMATE, [KM11] "twice" at threshold).
    double rifleSootAxis = 1.5;
    // Tattooing diameter = 1 cm + 0.25 × d (ESTIMATE; sole basis [KM17]).
    double stippleDiaBaseCm = 1.0, stippleDiaPerCm = 0.25;
    // Tattooing density N0 × exp(−(d/d0)²), d0 = D/2; N0 flake 1, flattened ball 2, ball 3 (ordering SOURCE [K8] pp. 123–124
    // qualitative; ratios and d0 ESTIMATE).
    double densityFlake = 1.0, densityFlatBall = 2.0, densityBall = 3.0;
    // Clothing: ball/flattened ball: tattooing present with ≤ 2 layers, 10% with 3 layers, none with 4+; flake: none with ≥ 1 layer (except d ≤ 5 cm). SOURCE [K8]
    // pp. 122, 127; 10% and 5 cm ESTIMATE.
    int clothBallMaxLayers = 2; double clothBall3Share = 0.10; double clothFlakeCloseCm = 5.0;
    // Hairy scalp: visible in 76% at d ≤ 5 cm, 36% at 5–15 cm, none beyond. SOURCE [KM26]; boundaries ESTIMATE.
    double scalpNearCm = 5.0, scalpNearShare = 0.76, scalpFarCm = 15.0, scalpFarShare = 0.36;
};

inline double SootThresholdCm(const Constants& C, Weapon w, Barrel b) {
    const double base = w == Weapon::Revolver ? C.sootRevolverCm : w == Weapon::Rifle ? C.sootRifleCm : C.sootPistolCm;
    if (w == Weapon::Rifle) return base;
    return base + (b == Barrel::Short ? -C.barrelShiftCm : b == Barrel::Long ? C.barrelShiftCm : 0.0);
}

inline double StippleThresholdCm(const Constants& C, Weapon w, Powder p) {
    if (w == Weapon::Rifle) return C.stippleRifleCm;
    return p == Powder::Ball ? C.stippleBallCm : p == Powder::FlattenedBall ? C.stippleFlatBallCm : C.stippleFlakeCm;
}

/** Range class (a silencer makes findings look one class more distant: close → intermediate, intermediate → distant; direction SOURCE [K8] pp. 68, 122,
 *  "one class" ESTIMATE). Caseless / air guns leave no soot or powder: everything other than contact counts as distant. */
inline Cls Classify(const Constants& C, Weapon w, Powder p, Barrel b, double dCm, bool silencer = false) {
    Cls c;
    if (dCm <= 0.0) c = Cls::Contact;
    else if (w == Weapon::None) c = Cls::Distant;
    else if (dCm < C.nearContactMaxCm) c = Cls::NearContact;
    else if (dCm <= SootThresholdCm(C, w, b)) c = Cls::Close;
    else if (dCm <= StippleThresholdCm(C, w, p)) c = Cls::Intermediate;
    else c = Cls::Distant;
    if (silencer && c == Cls::Close) c = Cls::Intermediate;
    else if (silencer && c == Cls::Intermediate) c = Cls::Distant;
    return c;
}

struct Findings {
    Cls cls = Cls::Distant;
    unsigned features = 0;
    double sootDiaCm = 0.0, stippleDiaCm = 0.0, stippleDensity = 0.0;
    int looseGrains = 0;
    bool Has(unsigned f) const { return (features & f) != 0; }
};

/** Soot halo diameter (cm); 0 beyond the threshold. */
inline double SootDiameterCm(const Constants& C, Weapon w, Barrel b, double dCm) {
    const double T = SootThresholdCm(C, w, b);
    if (w == Weapon::None || dCm > T) return 0.0;
    const double x = w == Weapon::Rifle ? dCm / C.rifleSootAxis : dCm;           // rifle: distance axis × 1.5
    const double Tx = w == Weapon::Rifle ? T / C.rifleSootAxis : T;
    auto lerp = [](double a, double b2, double t) { return a + (b2 - a) * std::min(1.0, std::max(0.0, t)); };
    if (x <= C.sootCoreCm) return C.sootCoreCm;
    const double peak = w == Weapon::Revolver ? C.sootPeakRevolverCm : C.sootPeakPistolCm;
    if (x <= C.sootPeakAtCm) return lerp(C.sootCoreCm, peak, (x - C.sootCoreCm) / (C.sootPeakAtCm - C.sootCoreCm));
    if (w == Weapon::Revolver) {
        if (x <= C.sootRevolverKneeAtCm) return lerp(peak, C.sootRevolverKneeCm, (x - C.sootPeakAtCm) / (C.sootRevolverKneeAtCm - C.sootPeakAtCm));
        return lerp(C.sootRevolverKneeCm, 0.0, (x - C.sootRevolverKneeAtCm) / (Tx - C.sootRevolverKneeAtCm));
    }
    return lerp(peak, 0.0, (x - C.sootPeakAtCm) / (Tx - C.sootPeakAtCm));
}

/** Class + visible findings + measurements. clothingLayers: clothing layers over the entrance. seed: deterministic choices. */
inline Findings Evaluate(const Constants& C, Weapon w, Powder p, Barrel b, double dCm, Region region, int clothingLayers,
                         bool silencer, uint64_t seed) {
    casing::Rng R(seed);
    Findings f;
    f.cls = Classify(C, w, p, b, dCm, silencer);
    const double D = StippleThresholdCm(C, w, p);
    switch (f.cls) {
    case Cls::Contact:
        f.features = Burn | TrackSoot;
        if (R.U() < C.imprintShare) f.features |= MuzzleImprint;
        break;
    case Cls::NearContact: f.features = WideSoot | Burn; break;
    case Cls::Close: f.features = Soot | Stipple; break;
    case Cls::Intermediate: f.features = Stipple; break;
    case Cls::Distant:
        f.features = AbrasionRing;
        if (w != Weapon::None && dCm <= C.looseGrainMaxCm) {
            f.looseGrains = (int)(R.U() * (C.looseGrainMax + 1));
            if (f.looseGrains > 0) f.features |= LooseGrains;
        }
        break;
    }
    if (f.Has(Soot) || f.Has(WideSoot)) f.sootDiaCm = SootDiameterCm(C, w, b, std::max(0.0, dCm));
    if (f.Has(Stipple)) {
        const double n0 = p == Powder::Ball ? C.densityBall : p == Powder::FlattenedBall ? C.densityFlatBall : C.densityFlake;
        const double d0 = 0.5 * D;
        f.stippleDiaCm = C.stippleDiaBaseCm + C.stippleDiaPerCm * dCm;
        f.stippleDensity = n0 * std::exp(-(dCm / d0) * (dCm / d0));
    }
    // Clothing: soot is drawn on the clothing; tattooing on the skin depends on powder shape and number of layers
    if (clothingLayers > 0) {
        if (f.features & (Soot | WideSoot | Burn | TrackSoot)) f.features |= ClothingSoot;
        if (f.Has(Stipple)) {
            bool keep;
            if (p == Powder::Flake && w != Weapon::Rifle) keep = dCm <= C.clothFlakeCloseCm;
            else keep = clothingLayers <= C.clothBallMaxLayers || (clothingLayers == C.clothBallMaxLayers + 1 && R.U() < C.clothBall3Share);
            if (!keep) { f.features &= ~(unsigned)Stipple; f.stippleDiaCm = f.stippleDensity = 0.0; }
        }
    }
    if (region == Region::HairyScalp && f.cls != Cls::Contact && f.cls != Cls::Distant) {
        const double share = dCm <= C.scalpNearCm ? C.scalpNearShare : dCm <= C.scalpFarCm ? C.scalpFarShare : 0.0;
        if (!(R.U() < share)) f.features &= ~(unsigned)(Soot | WideSoot | Stipple);
        f.features |= HairResidue;
    }
    if (region == Region::Palm) {
        f.features &= ~(unsigned)AbrasionRing;                     // palm: no abrasion ring (SOURCE [K8] pp. 64, 78)
        if (f.Has(Stipple)) { f.features &= ~(unsigned)Stipple; f.features |= EmbeddedGrains; }
    }
    return f;
}

} // namespace rof

} // namespace wb
