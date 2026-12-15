// SPDX-License-Identifier: MIT
// wbsim/tissue.h — Tissue parameters, anatomical tags and tissue presets.
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <cstdint>

#include "vec3.h"

namespace wb {

// ---------------------------------------------------------------- parameters
enum class ETear : uint8_t { None, Tube, Stellate, Radial };  // Thoma 2023 tear patterns

struct TissueParams {
    const char* name = "gelatin"; // display name (lowercase ASCII, unique among presets)
    double rho = 1040.0;        // kg/m³
    double sigma = 2.66e6;      // Pa  strength term. Gelatin: CALIBRATED (Jussila 2004 BB)
    bool elastic = true;        // elastic/inelastic distinction per Hollerman 1990 / Fackler 1987
    ETear tear = ETear::None;   // tear pattern of the wound channel (Thoma 2023), descriptive only
    int id = 0;                 // organ id used by the caller/host application
    // Surface/plate behaviour
    double entryEnergyDensity = 0.0; // J/m², energy paid once on entering the region (skin threshold; fracture initiation in bone)
    bool bone = false;          // bone: ricochet check, defect and fragment recording
    bool bevels = true;         // Quatrehomme 1997: no bevelling in orbit, sphenoid, thin temporal bone
    // Damage
    double failStrain = 0.0;    // circumferential strain tolerance in the temporary cavity (effective); 0 = no stretch damage computed
    double cavTolRadius = 0.0;  // m: cavity up to this radius is tolerated elastically (only the excess causes damage)
    double organMass = 0.0;     // kg (for AAST "% parenchymal damage"); 0 = unknown
    uint8_t aast = 0;           // 0 none, 1 liver, 2 spleen, 3 kidney (AAST 2018 scale)
    uint32_t tags = 0;          // anatomical tags (ETag), for trajectory classification
    // Bleeding (see FindBleedingSources; values tied to the same source list as BleedingConstants)
    double bloodFlow = 0.0;     // m³/s, resting blood flow of the tissue; 0 = produces no bleeding source
    double lumenDiameter = 0.0; // m, large vessels only
};

// Anatomical tags (head trajectory class; Gressot 2014 classes)
enum ETag : uint32_t {
    TagHemiL = 1u << 0, TagHemiR = 1u << 1, TagFrontal = 1u << 2, TagVentricle = 1u << 3,
    TagPosteriorFossa = 1u << 4, TagBrainstem = 1u << 5, TagCollectingSystem = 1u << 6,
    TagMajorArtery = 1u << 7, TagMajorVein = 1u << 8, TagLimb = 1u << 9
};

inline TissueParams Gelatin10() { return TissueParams{}; }

// Skull vault (tabula externa + diploe + tabula interna, as a single homogeneous plate).
// σ and e0: CALIBRATED, DiMaio 2015 fresh human skull, 9 mm 125 gr lead RN; 4–6 mm → ~90 m/s, 7–9 mm → ~107 m/s.
// e0 = 0.17 J/mm²; independent comparison: Kneubuehl bone threshold energy density 0.19–0.22 J/mm².
// ρ = 1800 kg/m³: ESTIMATE (cortical ~1900, diploe lighter).
inline TissueParams SkullVault(int id = 1) {
    TissueParams t; t.name = "skull_vault"; t.rho = 1800.0; t.sigma = 68e6; t.elastic = false;
    t.entryEnergyDensity = 0.17e6; t.bone = true; t.bevels = true; t.id = id; return t;
}
// Thin bone (orbit, greater wing of sphenoid, temporal squama): same material, no bevel. Thickness comes from geometry.
inline TissueParams ThinBone(int id = 2) { TissueParams t = SkullVault(id); t.name = "thin_bone"; t.bevels = false; return t; }
// Skin: perforation threshold 0.19 J/mm² (Jussila 2005 Table 5, .38 LRN @58 m/s; human skin range 0.12–0.26, Kerkhoff 2025).
// σ taken equal to muscle (ESTIMATE; Maiden 2014 muscle σ ≈ 4.4 MPa); ρ = 1100 kg/m³ (ESTIMATE, slightly denser than muscle).
inline TissueParams Skin(int id = 3) {
    TissueParams t; t.name = "skin"; t.rho = 1100.0; t.sigma = 4.4e6; t.elastic = true;
    t.entryEnergyDensity = 0.19e6; t.id = id; return t;
}
// Organs: σ back-solved from Maiden 2014 BB J/m, 37 °C; see docs/MODEL.md.
// Stretch damage: dead-tissue radius r_s = √(R² − R0²) / √((1+ε)² − 1), R = peak cavity radius in gelatin.
//  Muscle: ε = 3.87 and R0 = 0, CALIBRATED jointly to two measurements of Janzon & Seeman 1985 (6 mm sphere cavity share 0.387; M16A1 0.33 g/J).
//  R0 > 0 (tolerating the handgun cavity, Fackler/Hollerman) proved inconsistent with these two measurements; open issue, see docs/MODEL.md.
//  Muscle: r_s ≈ 0.21 R. Inelastic tissues ε = 0.3 × muscle → r_s ≈ 0.52 R (Thoma 2023: stellate tears extend to the cavity size;
//  tissue between them stays viable, so the dead zone is taken as half; ESTIMATE). Lung ε = 1.5 × muscle, ESTIMATE.
constexpr double kCavTolElastic = 0.0;
constexpr double kFailStrainMuscle = 3.87;
constexpr double kFailStrainInelastic = 0.3 * kFailStrainMuscle;
inline TissueParams Muscle(int id = 10) { TissueParams t; t.name = "muscle"; t.rho = 1060; t.sigma = 4.4e6; t.failStrain = kFailStrainMuscle; t.cavTolRadius = kCavTolElastic; t.id = id; return t; }
inline TissueParams Liver(int id = 11) { TissueParams t; t.name = "liver"; t.rho = 1060; t.sigma = 4.1e6; t.elastic = false; t.failStrain = kFailStrainInelastic; t.organMass = 1.5; t.aast = 1; t.tear = ETear::Stellate; t.bloodFlow = 1350 * 1e-6 / 60.0; t.id = id; return t; }
inline TissueParams Spleen(int id = 12) { TissueParams t; t.name = "spleen"; t.rho = 1060; t.sigma = 5.9e6; t.elastic = false; t.failStrain = kFailStrainInelastic; t.organMass = 0.15; t.aast = 2; t.tear = ETear::Stellate; t.bloodFlow = 150 * 1e-6 / 60.0; t.id = id; return t; }
inline TissueParams Kidney(int id = 13) { TissueParams t; t.name = "kidney"; t.rho = 1050; t.sigma = 4.8e6; t.elastic = false; t.failStrain = kFailStrainInelastic; t.organMass = 0.15; t.aast = 3; t.tear = ETear::Radial; t.bloodFlow = 550 * 1e-6 / 60.0; t.id = id; return t; }
// Organ blood flows for bleeding: liver 1350 and kidney (single) 550 mL/min SOURCE [KB1] p. 206 Table 17-1 (both kidneys 1100);
// spleen 150 mL/min SOURCE [KB2] (3% of cardiac output); heart = cardiac output (design decision). Heart: chamber-wound loss is fed by cardiac output; organMass 0.3 kg ESTIMATE.
inline TissueParams Heart(int id = 15) { TissueParams t; t.name = "heart"; t.rho = 1060; t.sigma = 2.2e6; t.elastic = false; t.failStrain = kFailStrainInelastic; t.organMass = 0.30; t.bloodFlow = 5000 * 1e-6 / 60.0; t.id = id; return t; }
// Femoral artery: lumen 8 mm (ESTIMATE; human common femoral 8.2–9.8 mm [KB3]), flow 350 mL/min (common femoral resting flow,
// SOURCE range 284–371 [KB4]; Doppler, supine rest 351–380, seated 295–313 mL/min [KB38] Table 2; in a predominantly female group
// 332 ± 104 mL/min [KB39] Table 4), limb (tourniquet applicable; bleeding limited by this flow, limbArteryInflowFactor). Segment choice (common / superficial femoral) is open; common femoral kept.
inline TissueParams FemoralArtery(int id = 16) { TissueParams t; t.name = "femoral_artery"; t.rho = 1060; t.sigma = 4.4e6; t.lumenDiameter = 8e-3; t.bloodFlow = 350 * 1e-6 / 60.0; t.tags = TagMajorArtery | TagLimb; t.id = id; return t; }
// Large vessels of the trunk and neck. Each vessel is a single segment (no subdivision into segments, ESTIMATE).
//  Aorta: lumen 25 mm SOURCE ascending aorta, normal-weight male 26.0 / female 24.7 mm [KB35] Table 32; flow = cardiac output 5 L/min,
//   SOURCE ascending aorta 4.4 ± 1.2 L/min [KB34] PDF p. 6 (within 1 SD). Flow drops in the descending and abdominal aorta (supraceliac 2.8,
//   infrarenal 0.9 L/min [KB36] Table I): the single-segment model keeps the ascending value (bleeding is limited by cardiac output anyway).
//  Inferior vena cava: lumen 22 mm ESTIMATE, flow ~3 L/min (~60% of cardiac output, upper segment incl. hepatic vein inflow) ESTIMATE; only the
//   infrarenal segment is measured, 23.6 ± 5.4 mL/s (~1.4 L/min) SOURCE [KB33] Table 2; the model value is above it (upper segment).
//  Common carotid (one side): lumen 6.3 ± 0.9 mm, flow 470 ± 120 mL/min SOURCE [KB32] Table 1 (n = 48, age 35 ± 12). Previous
//   values 7 mm / 400 mL/min (ESTIMATE).
inline TissueParams Aorta(int id = 17) { TissueParams t; t.name = "aorta"; t.rho = 1060; t.sigma = 4.4e6; t.lumenDiameter = 25e-3; t.bloodFlow = 5000 * 1e-6 / 60.0; t.tags = TagMajorArtery; t.id = id; return t; }
inline TissueParams VenaCava(int id = 18) { TissueParams t; t.name = "vena_cava"; t.rho = 1060; t.sigma = 4.4e6; t.lumenDiameter = 22e-3; t.bloodFlow = 3000 * 1e-6 / 60.0; t.tags = TagMajorVein; t.id = id; return t; }
inline TissueParams CarotidArtery(int id = 19) { TissueParams t; t.name = "carotid_artery"; t.rho = 1060; t.sigma = 4.4e6; t.lumenDiameter = 6.3e-3; t.bloodFlow = 470 * 1e-6 / 60.0; t.tags = TagMajorArtery; t.id = id; return t; }
// Tissues from voxel anatomy (CT, TotalSegmentator). All ESTIMATE, textbook order of magnitude; source list
// in docs/REFERENCES.md [K2] (see also docs/MODEL.md). Not used in calibration tests.
//  Cancellous bone: apparent density of trabeculae + marrow ~1.2 g/cm³, compressive strength from a few up to 15 MPa → σ 10 MPa.
//   The cortical shell (ThinBone) carries the entry threshold and the bone event; the interior opens no bone event, and no stretch
//   damage is applied, on the assumption that the temporary cavity does not open in a rigid medium.
//  Cartilage (costal cartilage, tracheal wall): stiffer than muscle, σ 8 MPa.
//  Hollow viscus (stomach, bowel): wall + contents average ρ 1030, σ 3.5 MPa; elastic (Fackler: bowel tolerates the cavity).
//  Fluid-filled organ (bladder, gallbladder): ρ 1010, σ 1 MPa; inelastic (hydraulic rupture of a filled sac).
//  Solid organ (pancreas, thyroid, adrenal, prostate): liver-like, σ 4.1 MPa, inelastic.
//  Fat: ρ 920, σ 1.5 MPa; elastic.
//  Spinal cord: brain parameters (nervous tissue); not included in the intracranial calculation.
//  Airway (tracheal lumen): air, ρ 1.2, σ 0.
//  Artery / vein: lumen and flow come from the per-region data supplied by the caller/host application (lumen diameter and resting flow on TissueParams).
inline TissueParams CancellousBone(int id = 20) { TissueParams t; t.name = "cancellous_bone"; t.rho = 1200; t.sigma = 10e6; t.elastic = false; t.id = id; return t; }
inline TissueParams Cartilage(int id = 21) { TissueParams t; t.name = "cartilage"; t.rho = 1100; t.sigma = 8e6; t.failStrain = kFailStrainMuscle; t.id = id; return t; }
inline TissueParams HollowViscus(int id = 22) { TissueParams t; t.name = "hollow_viscus"; t.rho = 1030; t.sigma = 3.5e6; t.failStrain = kFailStrainMuscle; t.tear = ETear::Tube; t.id = id; return t; }
inline TissueParams FluidOrgan(int id = 23) { TissueParams t; t.name = "fluid_filled_organ"; t.rho = 1010; t.sigma = 1.0e6; t.elastic = false; t.failStrain = kFailStrainInelastic; t.tear = ETear::Stellate; t.id = id; return t; }
inline TissueParams SolidOrgan(int id = 24) { TissueParams t; t.name = "solid_organ"; t.rho = 1050; t.sigma = 4.1e6; t.elastic = false; t.failStrain = kFailStrainInelastic; t.tear = ETear::Stellate; t.id = id; return t; }
inline TissueParams Fat(int id = 25) { TissueParams t; t.name = "fat"; t.rho = 920; t.sigma = 1.5e6; t.failStrain = kFailStrainMuscle; t.id = id; return t; }
inline TissueParams Airway(int id = 26) { TissueParams t; t.name = "airway"; t.rho = 1.2; t.sigma = 0.0; t.id = id; return t; }
inline TissueParams Artery(int id = 27) { TissueParams t; t.name = "artery"; t.rho = 1060; t.sigma = 4.4e6; t.tags = TagMajorArtery; t.id = id; return t; }
inline TissueParams Vein(int id = 28) { TissueParams t; t.name = "vein"; t.rho = 1060; t.sigma = 4.4e6; t.tags = TagMajorVein; t.id = id; return t; }

// Lung density 400 kg/m³: SOURCE (range) — specific gravity of aerated lung 0.4–0.5 (Amato 1974, docs/REFERENCES.md
// [KA35] p. 567); range 0.13–0.75 [KA14]. Other lung parameters ESTIMATE.
inline TissueParams Lung(int id = 14) { TissueParams t; t.name = "lung"; t.rho = 400; t.sigma = 2.8e6; t.failStrain = 1.5 * kFailStrainMuscle; t.cavTolRadius = kCavTolElastic; t.tear = ETear::Tube; t.id = id; return t; }

// Brain: same retardation as gelatin (ESTIMATE; Jussila 2005: retardation similar to muscle, very low strength), inelastic.
inline TissueParams Brain(int id = 4) {
    TissueParams t; t.name = "brain"; t.elastic = false; t.failStrain = kFailStrainInelastic; t.id = id; return t; // failStrain ESTIMATE (muscle × 0.3)
}

} // namespace wb
