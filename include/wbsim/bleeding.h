// SPDX-License-Identifier: MIT
// wbsim/bleeding.h — Bleeding sources and blood-loss timeline.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "damage.h"
#include "head.h"
#include "penetration.h"

namespace wb {

// ---------------------------------------------------------------- bleeding (docs/MODEL.md)
// Bleeding sources and blood-loss timeline from a shot outcome. This is a MODEL, not the actual course of any single patient.
// It produces no individual survival percentage. Published cohort outcomes are shown separately as "study cards" by the host application.
//
// All bleeding constants are in BleedingConstants; each is tied to an entry in docs/REFERENCES.md:
//   [K1] ATLS 10th ed. (ACS 2018), Chapter 3, pp. 48–50, Table 3-1   [K2] Guyton & Hall 14th ed. (blood volume, organ blood flow)
//   [K3] Nadler 1962 (blood volume)   [K4] Measurement of bleeding rate from a vessel transection
//   [KBn]: source list in docs/REFERENCES.md.
// Label SOURCE: value taken directly from a primary source (nothing invented). CALIBRATED: fitted to data. ESTIMATE: awaiting a source.
struct BleedingConstants {
    double bloodVolumePerKg = 70e-6;  // m³/kg. SOURCE [K1] p. 48: adult blood volume ~7% of body weight (70 kg → ~5 L).
                                      //   Inter-individual variability is acknowledged [K3]. In obese patients ideal body weight should be used (same source).
                                      //   Matches [KB1] p. 307 and [KB22] (70 at BMI 22). Nadler formula ([KB23], secondary citation)
                                      //   gives 4.82 L for a 70 kg / 1.75 m male: model within 1.6%. For women and overweight persons the model is 11–21% high.
    double classII  = 0.15;           // fraction of blood volume lost, class thresholds. SOURCE [K1] Table 3-1, p. 49:
    double classIII = 0.30;           //   I < 15%, II 15–30%, III 31–40%, IV > 40% (table data from Mutschler 2013).
    double classIV  = 0.40;           //   (class IV threshold, same source)
    double shockFraction = 0.30;      // model "shock sign" = onset of class III. SOURCE [K1] p. 50: class III is the smallest loss that consistently
                                      //   lowers systolic pressure. Kragh 2009 defines shock by a weak/absent radial
                                      //   pulse; mapping that definition to class III is an ESTIMATE.
    double cardiacOutput = 5.0e-3 / 60.0; // m³/s (5 L/min at rest). SOURCE [KB1] p. 174 (~5000 mL/min); range 5–6.7 L/min [KB2]
    double organBleedGain = 0.5;      // fraction of the damaged organ's share of blood flow that escapes. ESTIMATE [K4]
    double mapDropStart = 0.30;       // loss fraction at which pressure starts to fall. SOURCE (qualitative) [K1] p. 50: in class II systolic
                                      //   pressure changes little, in class III it falls measurably. Transfer from systolic to mean pressure is an ESTIMATE.
    double mapZeroAt = 0.60;          // loss fraction at which pressure reaches zero (linear). ESTIMATE [K1]: class IV "death within minutes" is
                                      //   qualitative; the source gives no numerical curve. Consistent with swine data: in controlled stepwise hemorrhage
                                      //   cardiac arrest at median 57% (45–65%) [KB13]. Not fitted to data (not CALIBRATED).
    double orificeCd = 0.13;          // effective flow coefficient through a vessel hole. CALIBRATED [KB5] + [KB6]: swine femoral artery, 6 mm
                                      //   hole, MAP 65 mmHg, 45 s loss 15.9–20.6 mL/kg (~850–960 mL/min); with Cd·A·√(2p/ρ), Cd ≈ 0.12–0.14.
                                      //   Not a physical orifice coefficient: it also includes upstream resistance. Previous value 0.6 (sharp-
                                      //   edged orifice, ESTIMATE) gave 4.1 L/min for the same hole. VALIDATION: [KB8] agrees, [KB7] does not
                                      //   (measurement ~2.4 times lower); tests/validate.cpp check "T1".
    double meanArterialPressure = 12.0e3; // Pa (~90 mmHg). SOURCE (derived) [KB1] p. 188: MAP ≈ 60% diastolic + 40% systolic;
                                      //   ~96 mmHg for 120/80. 90 mmHg kept (flow difference via √ is 3%).
    double venousPressureFraction = 0.06; // venous pressure / MAP (~5.4 mmHg). SOURCE [KB1] p. 188: small peripheral veins 4–6 mmHg.
                                      //   Previous value 0.1 (ESTIMATE).
    double vesselFlowCapFactor = 8.0; // upper limit of a vessel source = this factor × the vessel's resting flow. CALIBRATED: in swine, bleeding from a 6 mm
                                      //   femoral hole is 7.7–9.4 times resting flow ([KB24] 102.55 mL/min; [KB5], [KB6]).
                                      //   Previous value 2 (bleeding from both ends, ESTIMATE) was ~4 times below the swine data.
    double limbArteryInflowFactor = 1.0; // additional upper limit of a limb-artery source = this factor × the vessel's resting flow.
                                      //   Bleeding from a transected limb artery cannot exceed the flow entering that artery from upstream.
                                      //   SOURCE (method) [KB37] p. 3 Eq. 1–2: the bleeding rate of a transected artery is taken as that artery's flow Qa;
                                      //   pp. 9–10 Case 4: gunshot transection of the left femoral artery, 20 min from injury to death (model 5.55–22.2 min,
                                      //   40% loss). The flow value is a human measurement (FemoralArtery(): 350 mL/min; [KB4], [KB38] Table 2, [KB39] Table 4).
                                      //   Factor 1: the [KB37] method itself; the burst of the first seconds is not modeled (ESTIMATE). In a swine punch
                                      //   hole the rate over the first 45 s is 1.6–2.1 [KB40] to 7.7–9.4 times resting flow [KB5], [KB6], [KB24]; in a punch
                                      //   hole the back wall stays intact, so the vessel does not constrict [KB5] p. 323. Complete transection is the case where
                                      //   the vessel can retract and constrict; the rate is not constant but depends on hole size, pressure and clotting [KB44].
                                      //   Result, 62 kg, complete femoral transection: 350 mL/min; shock (30%) ~3.7 min, class IV (40%) ~5.1 min. Comparison:
                                      //   [KB37] 5.55–22.2 min to 40%; swine 3.5 mm hole ~1 L in 15–20 min [KB11] p. 3; > 60% loss in < 1 min
                                      //   only as the experimental worst case [KB43]. Previous behavior (orifice + 8 × cap): 1.9 L/min, shock < 1 min.
                                      //   T1 (orifice branch only, swine 6 mm hole) is not affected by this cap. Not applied to trunk vessels.
    double dt = 1.0;                  // s, time step
};

struct BleedingSource {
    int id = 0;
    const char* name = "";
    double rate0 = 0;   // m³/s, initial rate (before pressure falls)
    bool limb = false;  // tourniquet can be applied
    bool vessel = false;
};

struct BleedingScenario {
    double bodyMassKg = 70.0;     // kg, sets blood volume (bloodVolumePerKg)
    double tourniquetTime = -1.0; // s; < 0 means no tourniquet. Stops limb sources only.
    double horizon = 24.0 * 3600.0; // s
    double sampleEvery = 30.0;    // s, curve sampling interval
};

struct BleedingTimeline {
    double bloodVolume = 0;       // m³
    double totalLoss = 0;         // m³, at end of horizon
    double tClassII = -1, tClassIII = -1, tClassIV = -1; // s, -1 if not reached
    double tShock = -1;           // s
    bool tourniquetApplied = false;
    bool shockAtTourniquet = false;
    double lossAtTourniquet = 0;  // m³
    double integratedSourceLoss = 0; // m³, sum over sources (conservation check)
    std::vector<double> sampleT, sampleLossFraction;
    std::vector<double> lossBySource; // m³
};

// Bleeding sources: each transected vessel and each perfused organ.
//  Vessel (TagMajorArtery/Vein): orifice flow Cd·A·√(2·p/ρ), A = min(lumen, crush channel) cross-section, p = MAP (artery) or
//  venousPressureFraction·MAP (vein); capped at vesselFlowCapFactor × the vessel's resting flow and at cardiac output; for a limb artery
//  also at limbArteryInflowFactor × resting flow. Organ: organ blood flow × damaged fraction × gain. Damaged fraction = dead tissue / organ mass.
// Orifice flow through a vessel hole (m³/s): A hole cross-section (m²), p pressure (Pa). Blood density 1060 kg/m³.
inline double VesselOrificeFlow(const BleedingConstants& BC, double A, double p) {
    return BC.orificeCd * A * std::sqrt(2.0 * std::fmax(p, 0.0) / 1060.0);
}

inline std::vector<BleedingSource> FindBleedingSources(const BleedingConstants& BC, const Result& r,
                                                       const std::vector<OrganDamage>& damage,
                                                       const std::vector<const TissueParams*>& tissuesById) {
    std::vector<BleedingSource> out;
    for (int id = 0; id < (int)tissuesById.size() && id < (int)r.pathByTissue.size(); ++id) {
        const TissueParams* T = tissuesById[id];
        if (!T || r.pathByTissue[id] <= 0.0 || T->bloodFlow <= 0.0) continue;
        BleedingSource s; s.id = id; s.name = T->name; s.limb = (T->tags & TagLimb) != 0;
        if (T->tags & (TagMajorArtery | TagMajorVein)) {
            s.vessel = true;
            const double crushA = r.crushVolByTissue[id] / std::fmax(r.pathByTissue[id], 1e-9); // mean channel cross-section
            const double lumenA = kPi * 0.25 * T->lumenDiameter * T->lumenDiameter;
            const double A = std::fmin(lumenA, std::fmax(crushA, 0.0));
            const double p = (T->tags & TagMajorArtery) ? BC.meanArterialPressure : BC.venousPressureFraction * BC.meanArterialPressure;
            // Cardiac output as physical upper limit (ESTIMATE): in the aorta and vena cava, orifice flow and 8 × flow exceed cardiac output.
            s.rate0 = std::fmin(std::fmin(VesselOrificeFlow(BC, A, p), BC.vesselFlowCapFactor * T->bloodFlow), BC.cardiacOutput);
            // Limb artery: bleeding limited by the arterial inflow into the limb (limbArteryInflowFactor, [KB37])
            if ((T->tags & TagMajorArtery) && s.limb)
                s.rate0 = std::fmin(s.rate0, BC.limbArteryInflowFactor * T->bloodFlow);
        } else {
            double frac = -1;
            for (const OrganDamage& d : damage) if (d.id == id) frac = d.fraction;
            if (frac < 0) frac = 0; // if organ mass is unknown no source is produced (unknown = 0, no hidden assumption)
            s.rate0 = BC.organBleedGain * frac * T->bloodFlow;
        }
        if (s.rate0 > 0) out.push_back(s);
    }
    return out;
}

// Timeline: dV/dt = Σ rate0_i · √(MAP(t)/MAP0); MAP falls linearly with the loss fraction (mapDropStart → mapZeroAt).
inline BleedingTimeline SimulateBleeding(const BleedingConstants& BC, const std::vector<BleedingSource>& src,
                                         const BleedingScenario& sc) {
    BleedingTimeline tl;
    tl.bloodVolume = BC.bloodVolumePerKg * sc.bodyMassKg;
    tl.lossBySource.assign(src.size(), 0.0);
    double lost = 0, nextSample = 0;
    for (double t = 0; t <= sc.horizon + 1e-9; t += BC.dt) {
        const double f = tl.bloodVolume > 0 ? lost / tl.bloodVolume : 0.0;
        if (t >= nextSample - 1e-9) { tl.sampleT.push_back(t); tl.sampleLossFraction.push_back(f); nextSample += sc.sampleEvery; }
        if (tl.tClassII < 0 && f >= BC.classII) tl.tClassII = t;
        if (tl.tClassIII < 0 && f >= BC.classIII) tl.tClassIII = t;
        if (tl.tClassIV < 0 && f >= BC.classIV) tl.tClassIV = t;
        if (tl.tShock < 0 && f >= BC.shockFraction) tl.tShock = t;
        const bool tq = sc.tourniquetTime >= 0 && t >= sc.tourniquetTime;
        if (tq && !tl.tourniquetApplied) {
            tl.tourniquetApplied = true; tl.lossAtTourniquet = lost; tl.shockAtTourniquet = f >= BC.shockFraction;
        }
        const double map = f <= BC.mapDropStart ? 1.0
                         : std::fmax(0.0, 1.0 - (f - BC.mapDropStart) / (BC.mapZeroAt - BC.mapDropStart));
        const double scale = std::sqrt(map);
        for (size_t i = 0; i < src.size(); ++i) {
            if (tq && src[i].limb) continue;
            const double dv = src[i].rate0 * scale * BC.dt;
            tl.lossBySource[i] += dv; lost += dv;
        }
        if (map <= 0.0) break; // circulation stopped (model limit)
    }
    tl.totalLoss = lost;
    for (double v : tl.lossBySource) tl.integratedSourceLoss += v;
    return tl;
}

// Eastridge 2011: TBI is the main cause in 83% of deaths deemed non-survivable. This is a classification label, not a probability:
// if the trajectory is posterior fossa / brainstem, "dominant cause: brain injury" is shown.
inline bool TbiDominant(const HeadOutcome& h) { return h.trajectory == EHeadTrajectory::PosteriorFossa || h.brainstem; }

} // namespace wb
