// SPDX-License-Identifier: MIT
// BallisticCore.h — engine-independent wound ballistics penetration core (C++17, header-only, no dependencies beyond the standard library).
// Units: SI (m, kg, s, J, Pa). Model decisions and sources: docs/MODEL.md, docs/REFERENCES.md.
// Confidence labels: CALIBRATED / VALIDATION / SOURCE / ESTIMATE (see docs/MODEL.md).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <vector>

namespace wb {

constexpr double kPi = 3.14159265358979323846;
// Yaw length meaning "never yaws" (stays nose-forward). Same value as the C macro INFINITY, but a double.
constexpr double kNoYaw = std::numeric_limits<double>::infinity();
inline double Deg(double r) { return r * 180.0 / kPi; }
inline double Rad(double d) { return d * kPi / 180.0; }

// ---------------------------------------------------------------- vector
struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(double X, double Y, double Z) : x(X), y(Y), z(Z) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    double Dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 Cross(const Vec3& o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
    double Len() const { return std::sqrt(Dot(*this)); }
    Vec3 Norm() const { double l = Len(); return l > 0 ? *this * (1.0 / l) : Vec3{1, 0, 0}; }
};

// ---------------------------------------------------------------- parameters
enum class ENose : uint8_t { Sphere, Round, Flat, HollowPoint, Spitzer };
enum class ETear : uint8_t { None, Tube, Stellate, Radial };  // Thoma 2023 tear patterns

struct TissueParams {
    const char* name = "gelatin";
    double rho = 1040.0;        // kg/m³
    double sigma = 2.66e6;      // Pa  strength term. Gelatin: CALIBRATED (Jussila 2004 BB)
    bool elastic = true;        // elastic/inelastic distinction per Hollerman 1990 / Fackler 1987
    ETear tear = ETear::None;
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
    double icpNearB = 1.323;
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
    int maxTissueId = 64;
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

        while (v > 1.0 && s < o.maxLen) {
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
                const double LgEff = b.yawLen * (K.rhoRef / std::fmax(T->rho, 1.0));
                tanHalf *= std::exp(o.dx / LgEff);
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

// ---------------------------------------------------------------- damage
// Devitalized tissue = crush zone + temporary-cavity stretch zone (Fackler: two mechanisms).
//  Crush zone mass: max(ρ·V_crush, (1 − cavity_share)·k·E)   [Jussila k; Janzon share]
//  Stretch zone mass: ρ·V_stretch   [tissue tolerance ε_tol; calibrated to Janzon 40% for muscle]
struct OrganDamage {
    int id = 0;
    const char* name = "";
    double path = 0, energy = 0;          // m, J
    double crushVol = 0, stretchVol = 0;  // m³
    double devitalizedMass = 0;           // kg
    double fraction = -1;                 // fraction of organ mass (−1 if organMass is unknown)
    double lacerationDepth = 0;           // m, farthest point from the surface along the path + devitalized-tissue radius (lower bound)
    int aastGrade = 0;                    // 0 = not applicable
    ETear tear = ETear::None;
    bool elastic = true;
};

// Devitalized tissue is limited by the volume the tissue occupies. groupOf[id] = region group the id belongs to (−1: unlimited),
// groupCapKg[g] = group mass (in a layered phantom, the organ the layer represents; in a 3D model, geometric intersection volume × ρ).
// If a group's total devitalized tissue exceeds its capacity, its members are scaled down by the same ratio. Without limits, results are unchanged.
struct DamageLimits {
    std::vector<int> groupOf;
    std::vector<double> groupCapKg;
};

// tissuesById[id] → parameters for that id (may be nullptr). Result: one record per tissue traversed.
inline std::vector<OrganDamage> AssessDamage(const Constants& K, const Result& r,
                                             const std::vector<const TissueParams*>& tissuesById,
                                             const DamageLimits* limits = nullptr) {
    std::vector<OrganDamage> out;
    for (int id = 0; id < (int)tissuesById.size() && id < (int)r.pathByTissue.size(); ++id) {
        const TissueParams* T = tissuesById[id];
        if (!T || r.pathByTissue[id] <= 0.0 || T->bone) continue;
        OrganDamage d;
        d.id = id; d.name = T->name; d.path = r.pathByTissue[id]; d.energy = r.energyByTissue[id];
        d.crushVol = r.crushVolByTissue[id]; d.stretchVol = r.stretchVolByTissue[id];
        d.tear = T->tear; d.elastic = T->elastic;
        const double crushZone = std::fmax(T->rho * d.crushVol, (1.0 - K.cavityShareMuscle) * K.devitPerJ * d.energy);
        d.devitalizedMass = crushZone + T->rho * d.stretchVol;
        out.push_back(d);
    }
    // Capacity limit
    if (limits) {
        std::vector<double> sum(limits->groupCapKg.size(), 0.0);
        for (const auto& d : out)
            if (d.id < (int)limits->groupOf.size()) { const int g = limits->groupOf[d.id]; if (g >= 0 && g < (int)sum.size()) sum[g] += d.devitalizedMass; }
        for (auto& d : out) {
            if (d.id >= (int)limits->groupOf.size()) continue;
            const int g = limits->groupOf[d.id];
            if (g < 0 || g >= (int)sum.size()) continue;
            const double cap = limits->groupCapKg[g];
            if (cap > 0.0 && sum[g] > cap) d.devitalizedMass *= cap / sum[g];
        }
    }
    for (auto& d : out) {
        const int id = d.id;
        const TissueParams* T = tissuesById[id];
        if (T->organMass > 0) d.fraction = std::fmin(1.0, d.devitalizedMass / T->organMass);
        // Laceration depth: half the chord for a perforating path, the whole path if the projectile stops inside; + equivalent radius of devitalized tissue
        const bool stopsInside = r.lastSByTissue[id] >= r.depth - 1e-6 && !r.exited && r.vEnd <= 1.0;
        const double geo = stopsInside ? d.path : 0.5 * d.path;
        const double rDev = d.path > 0 ? std::sqrt(d.devitalizedMass / (T->rho * kPi * d.path)) : 0.0;
        d.lacerationDepth = geo + rDev;
        // AAST 2018 (Kozar et al.): liver/spleen I <1 cm, II 1–3 cm, III >3 cm;
        // liver IV parenchymal damage 25–75%, V >75% (IV/V mapping for spleen ESTIMATE). Kidney II ≤1 cm, III >1 cm, IV collecting system.
        const double cm = d.lacerationDepth * 100.0;
        if (T->aast == 1 || T->aast == 2) {
            d.aastGrade = cm < 1.0 ? 1 : (cm <= 3.0 ? 2 : 3);
            if (d.fraction >= 0.25) d.aastGrade = 4;
            if (d.fraction > 0.75) d.aastGrade = 5;
        } else if (T->aast == 3) {
            d.aastGrade = cm <= 1.0 ? 2 : 3;
        }
    }
    // Kidney IV: if the path passed through tissue tagged as collecting system
    bool collecting = false;
    for (int id = 0; id < (int)tissuesById.size() && id < (int)r.pathByTissue.size(); ++id)
        if (tissuesById[id] && (tissuesById[id]->tags & TagCollectingSystem) && r.pathByTissue[id] > 0) collecting = true;
    if (collecting) for (auto& d : out) if (tissuesById[d.id]->aast == 3) d.aastGrade = std::max(d.aastGrade, 4);
    return out;
}

// Head trajectory class and published outcome rates (Gressot 2014, 119 patients, post-resuscitation; Kelly 2021).
enum class EHeadTrajectory : uint8_t { None, Unihemispheric, Bifrontal, Bihemispheric, PosteriorFossa };

struct HeadOutcome {
    EHeadTrajectory trajectory = EHeadTrajectory::None;
    bool transventricular = false, brainstem = false;
    int baylorTrajectoryPoints = 0;  // 2: posterior fossa or bihemispheric (pure bifrontal excluded)
    double mortalityGressot = -1;    // mortality of the class, Gressot 2014 Table 3
    int baylorScore = -1;            // if patient variables are given
    double mortalityBaylor = -1;     // Gressot: 0–1 ~25%, 2 ~50%, 3–5 ~75%
};

struct PatientVars { int age = -1; int gcs = -1; int pupilsReactive = -1; }; // -1 = unknown

inline HeadOutcome ClassifyHead(const Result& r, const std::vector<const TissueParams*>& tissuesById, const PatientVars& pv = {}) {
    HeadOutcome h;
    uint32_t hit = 0, hitNonFrontalHemi = 0;
    for (int id = 0; id < (int)tissuesById.size() && id < (int)r.pathByTissue.size(); ++id) {
        const TissueParams* T = tissuesById[id];
        if (!T || r.pathByTissue[id] <= 0) continue;
        hit |= T->tags;
        if ((T->tags & (TagHemiL | TagHemiR)) && !(T->tags & TagFrontal)) hitNonFrontalHemi |= T->tags;
    }
    if (!(hit & (TagHemiL | TagHemiR | TagPosteriorFossa | TagBrainstem))) return h;
    h.transventricular = (hit & TagVentricle) != 0;
    h.brainstem = (hit & TagBrainstem) != 0;
    const bool both = (hit & TagHemiL) && (hit & TagHemiR);
    if (hit & (TagPosteriorFossa | TagBrainstem)) { h.trajectory = EHeadTrajectory::PosteriorFossa; h.mortalityGressot = 0.75; }
    else if (both && !hitNonFrontalHemi) { h.trajectory = EHeadTrajectory::Bifrontal; h.mortalityGressot = 0.389; }
    else if (both) { h.trajectory = EHeadTrajectory::Bihemispheric; h.mortalityGressot = 0.676; }
    else { h.trajectory = EHeadTrajectory::Unihemispheric; h.mortalityGressot = 0.327; }
    h.baylorTrajectoryPoints = (h.trajectory == EHeadTrajectory::PosteriorFossa || h.trajectory == EHeadTrajectory::Bihemispheric) ? 2 : 0;
    if (pv.age >= 0 && pv.gcs >= 0 && pv.pupilsReactive >= 0) {
        h.baylorScore = (pv.age > 35 ? 1 : 0) + (pv.gcs <= 4 ? 1 : 0) + (pv.pupilsReactive ? 0 : 1) + h.baylorTrajectoryPoints;
        h.mortalityBaylor = h.baylorScore <= 1 ? 0.25 : (h.baylorScore == 2 ? 0.50 : 0.75);
    }
    return h;
}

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
    double classIV  = 0.40;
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
    double bodyMassKg = 70.0;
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

// ---------------------------------------------------------------- closed skull
// Karger 1995: widespread skull fracture is caused by the pressure that the temporary cavity in the brain creates inside the closed skull.
// Two separate pressures:
//  pWall: pressure on the inner surface of the skull → drives indirect and concentric fractures. p = k·E_brain (Dittmann).
//  pNear: pressure near the bullet path → brain tissue expulsion / backspatter, local damage. p = a·F^b (Watkins).
// Radial (secondary) fractures form before the pressure, through local energy transfer at bone perforation (Karger; Smith 1987).

struct RadialFractureSet {
    int boneEventIndex = -1;  // perforation in Result::boneEvents
    int count = 0;
    double length = 0;        // m (mean per line)
    double energyInBone = 0;  // J, deposited in the plate
};

struct IntracranialResult {
    double energyBrain = 0;   // J
    double peakForceBrain = 0;// N
    double pWall = 0, pNear = 0;      // Pa
    bool pNearExtrapolated = false;   // peak dE/dx above the calibration range: pNear unreliable
    double probIndirect = 0, probExplosive = 0;
    bool indirect = false, explosive = false;
    int concentricGenerations = 0;    // Hart 2005: number of generations increases with energy (numerical relation is an ESTIMATE)
    double concentricRadius = 0;      // m, radius of the first concentric ring
    double tConcentric = 0;           // s, time of concentric/indirect fracture (radials at t=0)
    std::vector<RadialFractureSet> radials;
};

inline double Logistic(double x) { return 1.0 / (1.0 + std::exp(-x)); }

// r: Penetrate result. brainIds: ids of soft tissues inside the skull. m: projectile mass (for radial energy).
// If rng is empty, the event is taken to occur when its probability is ≥ 0.5.
inline IntracranialResult Intracranial(const Constants& K, const Result& r, const std::vector<int>& brainIds,
                                       double m, const std::function<double()>& rng = {}) {
    IntracranialResult I;
    for (int id : brainIds) {
        if (id < 0) continue;
        if (id < (int)r.energyByTissue.size()) I.energyBrain += r.energyByTissue[id];
        if (id < (int)r.maxForceByTissue.size()) I.peakForceBrain = std::fmax(I.peakForceBrain, r.maxForceByTissue[id]);
    }
    I.pWall = K.icpWallPerJ * I.energyBrain;
    I.pNear = I.peakForceBrain > 0 ? K.icpNearA * std::pow(I.peakForceBrain, K.icpNearB) : 0.0;
    I.pNearExtrapolated = I.peakForceBrain > K.icpNearFMaxCal;
    if (I.pWall > 0) {
        I.probIndirect = Logistic(std::log(I.pWall / K.pIndirect50) / K.pLogWidth);
        I.probExplosive = Logistic(std::log(I.pWall / K.pExplosive50) / K.pLogWidth);
    }
    const double r1 = rng ? rng() : -1.0, r2 = rng ? rng() : -1.0;
    I.indirect = r1 >= 0 ? r1 < I.probIndirect : I.probIndirect >= 0.5;
    I.explosive = r2 >= 0 ? r2 < I.probExplosive : I.probExplosive >= 0.5;
    if (I.explosive) I.indirect = true;

    double maxRadialLen = 0;
    for (int i = 0; i < (int)r.boneEvents.size(); ++i) {
        const BoneEvent& e = r.boneEvents[i];
        if (e.kind == EBoneEvent::Ricochet) continue;
        RadialFractureSet rf; rf.boneEventIndex = i;
        rf.energyInBone = 0.5 * m * (e.vBefore * e.vBefore - e.vAfter * e.vAfter);
        if (rf.energyInBone > K.radialRefEnergy * 0.5) {
            rf.count = (int)std::lround(std::fmin(8.0, std::fmax(0.0, 2.0 + 1.5 * std::log(rf.energyInBone / K.radialRefEnergy))));
            rf.length = std::fmin(0.08, K.radialLenPerSqrtJ * std::sqrt(rf.energyInBone));
        }
        maxRadialLen = std::fmax(maxRadialLen, rf.length);
        I.radials.push_back(rf);
    }
    if (I.indirect) {
        // Concentric fracture: ring connecting the radials (Karger; Smith 1987). Number of generations from log pressure.
        I.concentricGenerations = std::max(1, std::min(4, 1 + (int)std::floor(std::log2(I.pWall / K.pIndirect50))));
        I.concentricRadius = 0.6 * maxRadialLen;
        I.tConcentric = K.concentricTime;
    }
    return I;
}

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

// ---- Body fall trajectory ----
// Cross 2006 (J Forensic Sci) pp. 3-4: H = g*T^2/2 (g = 9.8 m/s^2), D = V*T + d; V horizontal launch speed, d takeoff offset
// (center of mass ~0.5 m from the edge, up to ~0.7 m when thrown). Air resistance is neglected for launches below ~10 m/s.
// The launch angle is not known from the scene: the result is not a single number but a speed range over the range of d.
inline double FallTimeS(double heightM) { return heightM > 0.0 ? std::sqrt(2.0 * heightM / 9.8) : 0.0; }
inline double FallLaunchSpeedMs(double heightM, double horizontalM, double takeoffM)
{
    const double t = FallTimeS(heightM);
    return t > 0.0 ? std::max(0.0, horizontalM - takeoffM) / t : 0.0;
}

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

// ---------------------------------------------------------------- shotgun pellet pattern
// Rule-based model for the scenario layer (docs/REFERENCES.md; docs/MODEL.md). Not coupled to projectile physics,
// does not touch calibration constants. Diameter = mean of the distances between the two outermost pellets along two roughly perpendicular axes
// (SOURCE [KM41] Alfonsi 1984 p. 85 "PD"; [KM42] Çakır 2003 p. 211; [KM36] p. 989); stray pellets are excluded from the measurement.
// No general formula: linear interpolation between table points (linearity SOURCE [KM41] Table 5, r 0.988–0.997;
// [KM42] Table 2, R 0.98–1.00; [KM43] Nag and Sinha 1992 p. 105, < 20 m; [K10] p. 289). The table is valid only for the same weapon + choke +
// cartridge ([KM42] p. 215; [KM36] p. 992); for a weapon of unknown choke the estimate can be completely wrong ([KM41]
// p. 90). Deterministic: placement from a seed via casing::Rng (splitmix64, Box–Muller).
namespace shotgun {

enum class Choke { Cylinder, Half, Full };   // cylinder (no choke), half choke, full choke

struct Point { double m, meanCm, sdCm; };   // distance (m) → mean diameter ± SD (cm)

// SOURCE [KM41] Alfonsi 1984 Table 3 (00 column): Winchester-Western Super X 12/70, 9 × 00 buckshot (mean 8.30 mm,
// 3.37 g; p. 84), 70 cm barrel (pp. 84–85: full choke Lames 801, half choke Breda Antares, cylinder Breda), for each distance × choke
// 5 shots, paper target; mean ± SD (cm). No patterns excluded (6 × 3 × 2 × 5 = 180).
constexpr int kTableN = 6;
inline constexpr Point kBuck00Cylinder70[kTableN] = { {5, 7.20, 0.89}, {10, 18.25, 3.56}, {15, 24.90, 4.52},
                                                      {20, 35.00, 8.51}, {30, 60.55, 15.64}, {40, 81.25, 26.48} };
inline constexpr Point kBuck00Half70[kTableN] = { {5, 5.10, 1.26}, {10, 10.70, 2.58}, {15, 17.45, 3.45},
                                                  {20, 24.30, 7.48}, {30, 32.55, 8.52}, {40, 46.75, 13.06} };
inline constexpr Point kBuck00Full70[kTableN] = { {5, 5.40, 0.94}, {10, 9.50, 2.69}, {15, 13.95, 2.64},
                                                  {20, 18.70, 4.68}, {30, 37.30, 7.91}, {40, 44.40, 13.66} };

struct Constants {
    // ≤ 1 m single mass: the pellets make a single hole, no pattern; diameter ~2.5 cm (range 2.0–3.0). SOURCE [KM36] Tables 6–8 (≤ 1 m
    // 2.0–2.5 cm); [KM42] Table 1 p. 212 (8 mm pellets, 0.7–1 m 2.4–3.0 cm) and p. 214 (no spread closer than 1 m); [KM44]
    // Şahan 2026 (No. 6, 25–50 cm 1.94–2.07 cm, no satellite holes up to 1 m). SD 0.25 cm calculated: 2.5 ± bandK × SD = 2.0–3.0.
    double singleMassMaxM = 1.0, singleMassCm = 2.5, singleMassSdCm = 0.25;
    // Band (mean ± bandK × SD) and inverse function: bandK = 2 (~95% for a normal distribution) ESTIMATE choice. SD from 5 shots ([KM41]
    // p. 85); the prediction interval of a single pattern can be wider (calculation: t(4, 0.975) × √(1 + 1/5) ≈ 3.0 SD).
    double bandK = 2.0;
    // Search limit = last table point (40 m); beyond it the last segment is extrapolated (ESTIMATE; [KM43] p. 105: beyond 20 m
    // growth accelerates, so extrapolation is a lower bound).
    double searchMaxM = 40.0;
    // Pellet position within the pattern: 2D Gaussian, σ = diameter / 3. Shape SOURCE (qualitative) [KM39] pp. 205, 210; [KM43] pp. 118, 121
    // (Gauss–Maxwell away from the center; density peak slightly off center, difference negligible for 9 pellets). Ratio calculated: for 9 pellets
    // the expected range along one axis is 2.97 σ (range of a normal sample, n = 9), coefficient of variation of the two-axis mean
    // 0.19; in [KM41] Table 3, SD / mean is 0.12–0.26 (calculation).
    double sigmaPerDiameter = 1.0 / 3.0;
    // Stray pellet (outside the main pattern, excluded from measurement): default 0 (the scenario supplies it with its data). [KM41]: no exclusions in 180 patterns;
    // [KM42] p. 211 "unusual deviations were not taken into account" (no count); [KM39] p. 209 No. 6 (~300 pellets) 1–3 per shot.
    // Position: [KM45] Boyer et al. 1989 Table 2 (12 × 00, cylinder 50.8 cm, 6.1–12.2 m, 22 valid shots, distances to center
    // in 0.5 cm bins): the outermost pellet was counted as a "stray" if it was ≥ 1.35 times as far out as the next one (criterion ESTIMATE) →
    // 5 of 22 shots (~23%, strayRoundFraction), stray / next 1.39–1.64; taking diameter ≈ 2 × distance of the next one
    // gives 0.70–0.82 diameters from the center (calculation). Farthest observed 15.25 cm (10.7 m). Band 0.70–0.85 diameter; uniform direction ESTIMATE.
    int strayDefault = 0;
    double strayMinPerDiameter = 0.70, strayMaxPerDiameter = 0.85;
    double strayRoundFraction = 5.0 / 22.0;   // calculated from [KM45] (12-pellet load; no count for 9-pellet loads), informational only
};

inline const Point* Table(Choke c) {
    return c == Choke::Full ? kBuck00Full70 : c == Choke::Half ? kBuck00Half70 : kBuck00Cylinder70;
}

/** ≤ 1 m: no pattern, single hole (SOURCE, above). */
inline bool IsSingleMass(const Constants& C, double distanceM) { return distanceM <= C.singleMassMaxM; }

struct Band {
    double meanCm = 0.0, sdCm = 0.0;
    double Lo(double k) const { return meanCm - k * sdCm; }
    double Hi(double k) const { return meanCm + k * sdCm; }
};

/** Mean diameter and SD at a distance. ≤ 1 m single mass; 1–5 m linear interpolation between single mass and the 5 m table point
 *  (calculation: the source has no 00 point between 1 and 5 m; in [KM42] Table 1 buckshot stays tight up to ~2 m, so interpolation there
 *  gives a slightly large diameter); 5–40 m linear between table points (points SOURCE, interpolation calculated); beyond 40 m the last
 *  segment is extrapolated (ESTIMATE). SD is interpolated the same way (calculation). */
inline Band DiameterAt(const Constants& C, Choke c, double distanceM) {
    Band b;
    b.meanCm = C.singleMassCm;
    b.sdCm = C.singleMassSdCm;
    if (distanceM <= C.singleMassMaxM) return b;
    const Point* T = Table(c);
    Point prev{C.singleMassMaxM, C.singleMassCm, C.singleMassSdCm};
    for (int i = 0; i < kTableN; ++i) {
        const Point& p = T[i];
        if (distanceM <= p.m || i == kTableN - 1) {
            const double t = (distanceM - prev.m) / (p.m - prev.m);
            b.meanCm = prev.meanCm + (p.meanCm - prev.meanCm) * t;
            b.sdCm = prev.sdCm + (p.sdCm - prev.sdCm) * t;
            return b;
        }
        prev = p;
    }
    return b;
}

/** Inverse of the mean curve: distance (m) at which the diameter equals the mean. Means increase with distance in all three tables. At or below
 *  the single-mass diameter, returns 1 m (upper bound; interpret with IsSingleMass). */
inline double MeanDistanceM(const Constants& C, Choke c, double diameterCm) {
    if (diameterCm <= C.singleMassCm) return C.singleMassMaxM;
    const Point* T = Table(c);
    Point prev{C.singleMassMaxM, C.singleMassCm, C.singleMassSdCm};
    for (int i = 0; i < kTableN; ++i) {
        const Point& p = T[i];
        if (diameterCm <= p.meanCm || i == kTableN - 1)
            return prev.m + (p.m - prev.m) * (diameterCm - prev.meanCm) / (p.meanCm - prev.meanCm);
        prev = p;
    }
    return C.searchMaxM;
}

struct Range { double loM = 0.0, hiM = 0.0; bool found = false, openHigh = false; };

/** Inverse function: distance range from a measured diameter. The smallest (mean + k SD
 *  ≥ diameter) and largest (mean − k SD ≤ diameter) of the distances whose band mean ± k × SD contains it, 0 – searchMaxM, 1 cm step. openHigh: the range hit the search limit (no upper
 *  bound). Results are reported as a range (SOURCE [K10] p. 290; [KM41] p. 83: estimates from few holes are unreliable). */
inline Range DistanceFromDiameter(const Constants& C, Choke c, double diameterCm, double k) {
    Range r;
    const double step = 0.01;
    const int n = (int)std::lround(C.searchMaxM / step);
    bool lo = false, hi = false;
    for (int i = 0; i <= n; ++i) {
        const double d = i * step;
        const Band b = DiameterAt(C, c, d);
        if (!lo && b.Hi(k) >= diameterCm) { r.loM = d; lo = true; }
        if (b.Lo(k) <= diameterCm) { r.hiM = d; hi = true; }
    }
    r.found = lo && hi && r.hiM >= r.loM;
    r.openHigh = r.found && r.hiM >= C.searchMaxM - 0.5 * step;
    return r;
}

/** Oblique-shot ellipse: minor axis = diameter (axis perpendicular to the shot; distance is read from it), major axis = minor / sin α; α is the angle
 *  between the line of fire and the surface (90° = perpendicular). SOURCE [K10] pp. 290–292; [KM42] p. 215; [KM43] p. 115. */
inline double ObliqueMajorCm(double minorCm, double alphaDeg) {
    return minorCm / std::sin(Rad(std::min(90.0, std::max(1.0, alphaDeg))));
}
/** Angle of incidence from the axis ratio (degrees): α = arcsin(minor / major). SOURCE [K10] p. 290. Valid only under the obliquity
 *  assumption: with few pellets, random scatter also lowers the ratio (see Pattern). */
inline double AngleFromAxesDeg(double minorCm, double majorCm) {
    if (majorCm <= 0.0) return 90.0;
    return Deg(std::asin(std::min(1.0, std::max(0.0, minorCm / majorCm))));
}

struct Pellet { double xCm = 0.0, yCm = 0.0; bool stray = false; };

/** Seeded deterministic pattern, from the center in the target plane (cm): x the (minor) axis perpendicular to the shot, y the axis elongated by obliquity.
 *  Main pellets 2D Gaussian, σ = sigmaPerDiameter × diameter; the last `strays` pellets are strays (strayMin–strayMax × diameter from center, direction
 *  uniform). alphaDeg < 90: the y axis is stretched by 1 / sin α (same rule as ObliqueMajorCm). At single-mass distance the caller
 *  passes singleMassCm (pellets inside the single hole). */
inline std::vector<Pellet> Pattern(const Constants& C, double diameterCm, int pellets, int strays, double alphaDeg, uint64_t seed) {
    std::vector<Pellet> v;
    if (pellets <= 0) return v;
    v.reserve((size_t)pellets);
    casing::Rng R(seed);
    const int s = std::max(0, std::min(strays, pellets));
    const double sigma = C.sigmaPerDiameter * diameterCm;
    const double stretch = ObliqueMajorCm(1.0, alphaDeg);
    for (int i = 0; i < pellets; ++i) {
        Pellet p;
        if (i >= pellets - s) {
            p.stray = true;
            const double rr = diameterCm * R.Uniform(C.strayMinPerDiameter, C.strayMaxPerDiameter);
            const double a = R.Uniform(0.0, 2.0 * kPi);
            p.xCm = rr * std::cos(a);
            p.yCm = rr * std::sin(a);
        } else {
            p.xCm = sigma * R.N();
            p.yCm = sigma * R.N();
        }
        p.yCm *= stretch;
        v.push_back(p);
    }
    return v;
}

struct Measure { double xSpanCm = 0.0, ySpanCm = 0.0, meanCm = 0.0, maxRadiusCm = 0.0; int counted = 0; };

/** Measurement (strays excluded): distance between the two outermost pellets along x and y (cm), meanCm the mean of both ([KM41] PD);
 *  maxRadiusCm: pellet farthest from the center, strays included (for hit checking). */
inline Measure MeasurePattern(const std::vector<Pellet>& v) {
    Measure m;
    double x0 = 0.0, x1 = 0.0, y0 = 0.0, y1 = 0.0;
    for (const Pellet& p : v) {
        m.maxRadiusCm = std::max(m.maxRadiusCm, std::sqrt(p.xCm * p.xCm + p.yCm * p.yCm));
        if (p.stray) continue;
        if (m.counted == 0) { x0 = x1 = p.xCm; y0 = y1 = p.yCm; }
        x0 = std::min(x0, p.xCm); x1 = std::max(x1, p.xCm);
        y0 = std::min(y0, p.yCm); y1 = std::max(y1, p.yCm);
        ++m.counted;
    }
    m.xSpanCm = x1 - x0;
    m.ySpanCm = y1 - y0;
    m.meanCm = 0.5 * (m.xSpanCm + m.ySpanCm);
    return m;
}

} // namespace shotgun

} // namespace wb
