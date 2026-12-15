# Physics model

This document describes the physics and injury model implemented in `wbsim-core`, a header-only C++17 wound-ballistics core.
It is written for researchers, forensic and medical educators, and simulation or game developers who need to know what the
code computes, where each number comes from and how far it can be trusted.

The code is the reference. Wherever this text gives a number, it is the value in the code or a value printed by the
validation program (`validate`), unless stated otherwise. Where the original design notes and the code disagree, this
document describes what the code does and records the disagreement in §15.

Bracketed keys such as `[KB32]` or `[KM41]` are the citation keys used in the source comments. They are resolved in
[REFERENCES.md](REFERENCES.md).

---

## Contents

1. [Scope and intended use](#1-scope-and-intended-use)
2. [Confidence labels](#2-confidence-labels)
3. [Units and conventions](#3-units-and-conventions)
4. [Penetration force model](#4-penetration-force-model)
5. [Yaw, deflection, fragmentation and expansion](#5-yaw-deflection-fragmentation-and-expansion)
6. [Temporary and permanent cavity](#6-temporary-and-permanent-cavity)
7. [Skin and bone plates](#7-skin-and-bone-plates)
8. [Closed skull](#8-closed-skull)
9. [Injury](#9-injury)
10. [Bleeding](#10-bleeding)
11. [Multi-target, re-entry and carry state](#11-multi-target-re-entry-and-carry-state)
12. [Forensic helper models](#12-forensic-helper-models)
13. [Parameter tables](#13-parameter-tables)
14. [Calibration and validation](#14-calibration-and-validation)
15. [Known limitations and open questions](#15-known-limitations-and-open-questions)

---

## 1. Scope and intended use

`wbsim-core` integrates a projectile along a straight-line-plus-deflection path through a sequence of tissues supplied by
the caller, and derives from that path: energy deposition per tissue, temporary and permanent cavity, bone events,
closed-skull pressure and fracture likelihoods, devitalized tissue mass, organ injury grades, head-trajectory class,
bleeding sources and a blood-loss timeline. It also contains small rule-based helpers used in forensic teaching scenarios:
cartridge-case ejection zones, range-of-fire findings, shotgun pattern size versus distance, and body-fall launch speed.

**Intended use: education and simulation.** The model is a deliberately simple, documented, partially calibrated
approximation. It is suitable for teaching the mechanisms of wound ballistics, for exploring how outputs respond to
inputs, and as a physically grounded component in simulations and games.

**Not intended for clinical or forensic decisions.** Do not use any output of this library to assess a real patient, to
reconstruct a real shooting, or to support expert testimony. Many parameters are estimates (see §2 and §13), several
validation comparisons are qualitative, and known disagreements with data are listed in §15.

### Lethality output policy

The library does **not** compute a survival or death probability for an individual. This is a design decision:

- No single "% death" number is produced for a simulated shot.
- For head wounds, `ClassifyHead` returns the trajectory class (unihemispheric, bifrontal, bihemispheric, posterior
  fossa / brainstem; plus a transventricular flag). Attached to the class is the **published group mortality** of that
  class in a real patient cohort (Gressot 2014, Table 3; 119 patients after resuscitation). This is a cohort statistic
  shown next to a class label, with its source, not a prediction for the simulated person. Kelly 2021 is cited as
  context: in 297 patients hospital mortality was 68.4 %, 32.6 % among those who survived the first 48 h, and the
  Baylor score overestimated mortality in that group.
- The Baylor score is computed only if the caller supplies patient variables (age, Glasgow Coma Scale, pupil
  reactivity). These belong to a patient, not to a projectile path, so the simulation never invents them. Without them,
  only the trajectory component of the score (0 or 2 points) is returned.
- The bleeding model reports times at which loss fractions cross the ATLS class thresholds. It does not convert these
  into survival. Published cohort outcomes (for example tourniquet studies) are meant to be shown by the host
  application as separate, sourced statements with their denominators.
- `TbiDominant` returns a classification label ("dominant cause: brain injury" for posterior-fossa or brainstem
  trajectories), motivated by Eastridge 2011 (TBI was the main cause in 83 % of deaths judged non-survivable). It is a
  label, not a probability.

---

## 2. Confidence labels

Every number in the model carries one of four labels. The source comments use Turkish words; the mapping is given in
brackets.

| Label | Meaning | Source-comment word |
|---|---|---|
| **CALIBRATED** | Fitted so that the model reproduces a specific measurement. Agreement with that measurement is therefore not evidence of validity. | KALİBRE |
| **VALIDATION** | Not fitted. Model output compared with independent data. Qualitative comparisons are marked as such. | DOĞRULAMA |
| **SOURCE** | Taken directly from a primary (or explicitly named secondary) source, without fitting. | KAYNAK |
| **ESTIMATE** | No source. A documented assumption, usually of textbook order of magnitude, or a design choice. | TAHMİN |

The validator also prints **CONSISTENCY** checks (Turkish *TUTARLILIK*): internal or qualitative plausibility checks
that test the model's logic, not its accuracy. Conservation checks (energy, path length, state carried between targets)
are a special case of these.

---

## 3. Units and conventions

- **Internal units are SI**: m, kg, s, J, N, Pa, m³/s. Angles in radians internally (`Rad()` and `Deg()` convert).
  Projectile presets use `Grain(g)` (1 gr = 6.479891·10⁻⁵ kg) and `Inch(x)` (0.0254 m).
- **Exceptions (forensic helpers, §12):** the range-of-fire helper uses centimetres; the shotgun helper uses metres for
  distance and centimetres for pattern size; the casing helper uses degrees and metres.
- **Entry energy densities** are stored in J/m² (0.17·10⁶ J/m² = 0.17 J/mm²).
- **Blood flows** are stored in m³/s (the presets write `mL/min × 1e-6 / 60`). Text below gives mL/min.
- **Force and energy per length are the same quantity**: F in N equals dE/dx in J/m.
- **Tissue sampling.** The caller provides a `TissueSampler`, a function from a point to a `Sample`:
  `t` (pointer to `TissueParams`, `nullptr` means outside tissue, i.e. air), `normal` (outward normal of the nearest
  surface of that region; a zero vector means incidence 0) and `confineR` (largest radius the temporary cavity may open
  to at that point; 0 means unbounded).
- **Tissue ids.** `TissueParams::id` is a caller-defined index into the per-tissue result arrays
  (`energyByTissue`, `pathByTissue`, …), which have length `Options::maxTissueId` (default 64).
- **Region entry.** A "new region" is detected when the sampled `TissueParams` pointer changes. Two adjacent layers that
  share the same pointer form one region.
- **Randomness.** All stochastic choices are explicit inputs: `Options::yawAzimuth`, `Options::fragRoll` and
  `Options::rng` (a `[0,1)` generator). With the defaults (`yawAzimuth = 0`, `fragRoll = -1`, empty `rng`) the core is
  deterministic: fragmentation happens if its probability is at least 0.5, there is no bone yaw kick, and the bevel ratio
  equals its geometric mean. The forensic helpers use a seeded splitmix64 generator (`casing::Rng`) so the same seed
  always gives the same result.

---

## 4. Penetration force model

### 4.1 Retarding force

The projectile is decelerated by a Poncelet-type force:

```
F = A(ψ, D) · [ ½ · ρ · Cd(ψ) · cdMul · v²  +  σ ]
```

| Symbol | Meaning |
|---|---|
| `A` | presented (projected) area at the current yaw angle ψ and current diameter D |
| `ρ` | tissue density |
| `Cd` | drag coefficient blended between nose, side and base values by ψ |
| `cdMul` | 1, or the fragmentation multiplier after fragmentation (§5.3) |
| `σ` | velocity-independent tissue strength term |

The inertial term grows with v²; the strength term makes the projectile stop at a finite depth on its own. An earlier
prototype used only a v² drag, with which a projectile never stops; that is why σ is part of every tissue.

**Projected area and Cd versus yaw** (`Core::Aero`):

```
Af = π/4 · D²                      (frontal area)
As = sideAreaFactor · D · L        (side area; sideAreaFactor = 0.9, ogive approximation)
A  = Af · |cos ψ| + As · |sin ψ|
Cd = Cd_end · cos²ψ + Cd_side · sin²ψ
Cd_end = Cd_nose   if cos ψ ≥ 0
       = Cd_base   if cos ψ < 0    (base-first after tumbling past 90°)
```

For a sphere (`ENose::Sphere`) the area is always `Af` and `Cd = cdSphere`.

Nose coefficients: sphere 0.25 (CALIBRATED), round 0.25 (ESTIMATE, assumed equal to a sphere cap), flat 0.38 (ESTIMATE),
hollow point 0.38 (ESTIMATE, treated as a flat face), spitzer 0.09 (CALIBRATED), side 0.58 (CALIBRATED), base 0.38
(ESTIMATE). Sources in §13.2.

### 4.2 Integration

`Core::Penetrate` advances in fixed steps of `dx = 0.25 mm` (`Options::dx = 2.5e-4`). Per step:

```
sample tissue at pos
if new region: apply entry cost / bone logic (§7)
update expansion (§5.4) and fragmentation (§5.3)
F   = A · (½ ρ Cd cdMul v² + σ)
E   = ½ m v²
dE  = min(E, F · dx)
v'  = sqrt(2 (E − dE) / m)
cavity radius, crush and stretch volume (§6)
lateral deflection dθ, then yaw growth (§5)
pos += dir · dx
```

The loop stops when `v ≤ 1 m/s`, when the path length reaches `Options::maxLen` (2 m, a safety limit), or when the
projectile leaves tissue and no re-entry is found (§11). Depth resolution is therefore one step (0.25 mm).

### 4.3 Energy bookkeeping

- `E0 = ½ m v0²` at entry.
- Each step credits `dE` to `energyByTissue[id]`. Each region entry with an entry energy density (skin, bone) credits
  the entry cost `e0 · A` to that tissue (§7.1). If the projectile cannot pay the entry cost, its whole remaining energy
  is credited to that tissue and it stops.
- `Eend = ½ m_end v_end²` at the end.
- Two mechanisms remove kinetic energy **without crediting any tissue**: on a ricochet the energy of the normal velocity
  component, `½ m (v cos i)²`, is discarded (§7.3); on fragmentation the kinetic energy of the lost mass,
  `½ Δm v²`, leaves with untracked fragments (§5.3). `EnergyIn()` returns `E0 − Eend` and therefore includes these.
- Per-tissue path length, peak force (peak dE/dx), crush volume, stretch volume and first/last path position are also
  recorded.

---

## 5. Yaw, deflection, fragmentation and expansion

### 5.1 Yaw growth

Instead of a constant "degrees per cm", yaw follows

```
dψ/ds = sin ψ / Lg_eff      →      tan(ψ/2) = tan(ψ0/2) · exp(s / Lg_eff)
Lg_eff = Lg · (ρ_ref / ρ),   ρ_ref = 1040 kg/m³
```

Growth is exponential at first (overturning moment), fastest at 90° and settles at 180° (base first), which reproduces
the observation that bullets in tissue can turn through to 180°. Implementation: `tan(ψ/2)` is multiplied by
`exp(dx / Lg_eff)` each step.

- `ψ0`, entry yaw: default 2°; Fackler 1987 gives 1–3° (SOURCE, range). Because the depth at which yaw becomes large
  depends on `ln ψ0`, drawing ψ0 from 1–3° gives natural shot-to-shot scatter.
- `Lg`, yaw length: per projectile. `kNoYaw` (infinity) means the projectile stays nose-forward (used for flat-nosed and
  expanding bullets and for spheres).
  - round-nose pistol bullets: 4.75 cm, CALIBRATED jointly with `cdSide` (two parameters, two data: .38 LRN 158 gr at
    304.5 m/s penetrates 52.5 cm (Ragsdale, via a secondary thesis source); 9 mm FMJ 124 gr deposits 233 J in the
    first 15 cm (Keys 2015)).
  - 5.56 mm M193: 4.0 cm, CALIBRATED on a single series (Jussila 2005 Table 7, pig thigh, "Berlin" series, 111 mm,
    211 J). No independent check.
  - 7.62×39 mm: 6.3 cm, CALIBRATED jointly with `cdSpitzer = 0.09` on four series of Jussila 2005 Table 7 (80, 93,
    154, 203 mm paths), log-RMS error 0.04.
- **Density scaling** (`Lg_eff`): ESTIMATE. A projectile turns more slowly in low-density tissue (lung).
- Yaw does not grow inside bone.
- `maxYaw` in the result is never smaller than the entry yaw.

### 5.2 Lateral deflection

A lift-like force in the yaw plane, proportional to `F · sin(2ψ) / 2`, turns the direction of travel:

```
dθ = kLift · F · sin(2ψ) / 2 / (m · max(v, 1)²) · dx        (not applied in bone)
dir ← dir · cos(dθ) + lat · sin(dθ)
```

`lat` is the unit vector of the yaw plane, perpendicular to `dir`, rotated by `Options::yawAzimuth` (φ). In Monte
Carlo use φ is drawn from [0, 2π), so deflections form a cone in 3D. `Result::theta` is the accumulated deflection.

`kLift = 1.75`, CALIBRATED to Kerkhoff 2023 (9 mm FMJ round nose, 6.55° at 23.5 cm, middle of the measured range). That
the same constant gives nearly the same deflection at 300 and 420 m/s (Kerkhoff found deflection independent of
velocity) was not fitted; see §14.2.

### 5.3 Fragmentation

Fragmentation is a property of the projectile design, modelled with a logistic curve in impact velocity:

```
P(frag) = 1 / (1 + exp(−(v_impact − v50) / w))
```

- The decision is made once per shot: with `Options::fragRoll ≥ 0`, fragment if `fragRoll < P`; otherwise
  (deterministic) fragment if `P ≥ 0.5`.
- It happens when yaw first exceeds `fragYaw = 60°` (ESTIMATE).
- Effect: mass × (1 − `massLoss`), Cd × `cdMul`. Lost fragments are not tracked (§4.3).
- M193 preset: `v50 = 760 m/s` (SOURCE: Stefanopoulos 2025, described in the design notes as not peer reviewed),
  `w = 40 m/s` (ESTIMATE), `massLoss = 0.4` (ESTIMATE), `cdMul = 1.8` (ESTIMATE).
- No separate damage bonus is given for fragmentation (Coupland 1999 is cited for "fragmentation is neither necessary
  nor sufficient for a large wound"); its effect enters only through F and the cavity.

### 5.4 Expansion

`Expansion{ratio, vMin, len}`: if the impact velocity is at least `vMin`, the diameter opens linearly from `d` to
`ratio · d` over the first `len` of tissue path, and the nose type becomes hollow point (`cdHP = 0.38`, ESTIMATE). The
decision is made with the first-target impact velocity and carried to later targets (§11). Expansion is permanent.

The 9 mm JHP preset uses `ratio 1.6, vMin 250 m/s, len 20 mm`, all ESTIMATE. Clothing or barrier plugging of the hollow
point is not modelled.

---

## 6. Temporary and permanent cavity

Two different quantities are kept apart and never substituted for each other.

| Quantity | Used for | Model |
|---|---|---|
| Peak temporary cavity radius | visualisation and tissue stretch damage | `r = √(F / (π · pCav))`, `pCav = 3.3·10⁵ Pa` |
| Permanent cavity (crush) | primary damage mechanism | `V_crush = ∫ A(ψ) dx`, the current presented area |

- `pCav = 3.3·10⁵ Pa` is CALIBRATED to Keys 2015 (9 mm FMJ peak cavity diameter ≈ 10 cm). The fitted value (~3.3 atm)
  is of the same order as the ~4 atm in tissue that Fackler gives citing Harvey; this is a consistency sign, not an
  independent check.
- No cavity opens in bone (`cavR = 0` in bone tissue).
- `Result::maxCavD` is the largest diameter along the path; `sMaxCav` its path position. Per-tissue crush volumes are in
  `crushVolByTissue`.

### Confinement in closed spaces

If the sampler supplies `confineR > 0` at a point, the cavity radius there is capped:

```
cavR = min(cavR, confineR)
```

In a brain this is the distance to the inner skull wall (Karger 1995: the cavity stays smaller in a closed skull). It
is a **purely geometric upper bound**: no extra reduction factor is applied because no numerical data were available.
The cap reduces stretch damage and the visual cavity; it does **not** change the crush channel or the intracranial
pressures (which are computed from F and deposited energy, §8). A layered phantom has no lateral boundary, so it does
not use `confineR`.

---

## 7. Skin and bone plates

### 7.1 Entry energy density

Each region may have an entry energy density `e0` (J/m²) paid **once on entry**:

```
E_entry = e0 · A          (A = presented area at that moment)
if E ≤ E_entry: projectile stops in that region, E credited to it
else:           v ← sqrt(2 (E − E_entry) / m)
```

Inside the region the ordinary force model applies with the region's ρ and σ. Path length in a plate comes from
geometry, so an oblique path through a plate is automatically longer.

| Tissue | e0 | Label and source |
|---|---|---|
| skin | 0.19 J/mm² | CALIBRATED, single point: Jussila 2005 Table 5 (.38 LRN at 58 m/s); human skin range 0.12–0.26 J/mm² (Kerkhoff 2025) |
| skull_vault, thin_bone | 0.17 J/mm² | CALIBRATED with σ = 68 MPa to DiMaio 2015 (fresh human skull vault, 9 mm 125 gr lead round nose): 4–6 mm → 290–300 ft/s (≈ 88–91 m/s), 7–9 mm → ≈ 350 ft/s (≈ 107 m/s) |

Weak independent comparison: Kneubuehl's bone threshold energy density, 0.19 J/mm² (6.35 mm and 7.65 mm Browning) and
0.22 J/mm² (9 mm Luger), is of the same order as the fitted 0.17. Kneubuehl's value derives from a 60 m/s threshold
velocity on bovine bone with the cortex removed, an experiment DiMaio criticises.

σ = 68 MPa is below the compressive strength usually quoted for cortical bone; the design notes consider that a
plausible order for a sandwich plate including diploë. ρ = 1800 kg/m³ is an ESTIMATE (cortical ~1900, diploë lighter).

### 7.2 Bone events

Each contact with a `bone` tissue produces a `BoneEvent`: `Perforation`, `Embedded` (energy exhausted inside the plate;
corresponds to DiMaio's depressed-fracture regime) or `Ricochet`. The event records arrival and exit positions, surface
normal, incidence angle, arrival and departure defect diameters, bevel flag, velocities before and after, path in bone
and removed mass. Distinguishing entry from exit wounds is left to the caller (order of events).

After the bone entry cost is paid, if an `rng` is supplied and the projectile has a finite yaw length, yaw is increased
by `boneYawKickMax · r`, `r ∈ [0,1)`, `boneYawKickMax = 10°`. Direction: Karger 1995 (bone contact causes early yaw).
Magnitude: ESTIMATE. Inside the plate yaw does not grow and no deflection is applied.

### 7.3 Ricochet criterion (ESTIMATE)

On entering a bone region with a known surface normal, the projectile ricochets if the energy of the normal velocity
component cannot pay the fracture-initiation cost while the total energy could:

```
½ m (v cos i)²  <  e0 · A   ≤   ½ m v²
```

`i` is the incidence angle from the normal. On ricochet the direction is mirrored about the surface, the normal
component is lost (`v ← v · sin i`), and the position is reset to the previous step. At most 3 ricochets per shot are
allowed (loop guard). No extra parameter is introduced; the threshold follows from the calibrated `e0`. The criterion has
no source. For a 9 mm FMJ at 360 m/s on a 6 mm vault, ricochet starts at 81.5° from the normal (validator, information
line; not compared with data).

### 7.4 Defect geometry and bevelling

Two diameters are recorded per perforation:

- **Arrival surface:** the current projected diameter `√(4A/π)` (larger for a yawed bullet).
- **Departure surface:** `max(w, arrival) · √ratio`, where `w` is the projected diameter at exit and `ratio` is the bevel
  area ratio.

Bevelling is always on the surface the projectile leaves: inner table at entry, outer table at exit. This reduces "inner
bevel at entry, outer bevel at exit" to a single rule.

```
ratio = max(1, exp(μ + s · z)),   z ~ N(0, 1)     (z = 0 without rng: geometric mean 1.92)
μ = 0.650,  s = 0.502
```

Lognormal parameters from Quatrehomme & İşcan 1998, Table 3 (35 skull entry wounds, inner/outer area ratio; geometric
mean 1.92, median 1.65, quartiles 1.33–2.37). SOURCE.

- The first perforation of a shot is always bevelled (Quatrehomme 1998: all but one).
- Later perforations (exits) are bevelled with probability 2/3 (Quatrehomme & İşcan 1997: about two thirds of exits show
  outer bevelling). This draw needs `rng`; without it they are bevelled.
- `thin_bone` (orbit, greater wing of sphenoid, thin squamous temporal) never bevels (Quatrehomme & İşcan 1997).

Removed bone mass = frustum volume × ρ:

```
V = π/12 · t_b · (Da² + Da·Dd + Dd²)
```

### 7.5 Bone fragments (visual only)

On perforation, `fragLargeCount = 3` large fragments (60 % of removed mass) leave roughly perpendicular to the plate
(−n, jittered), and `fragSmallCount = 8` small fragments spread along the projectile path. Speeds are 0.3× and 0.6× of the
projectile's post-plate speed. The direction pattern follows a 2024 angled-shot study; counts, mass share and speeds
are ESTIMATE. **Fragments do not enter the damage calculation**: according to that study they do not carry enough
energy to open their own wound channel.

---

## 8. Closed skull

The source of widespread skull fracture in head shots is not projectile contact but the pressure that the temporary
cavity in the brain creates inside the closed skull (Karger 1995; Hart 2005). Without a brain, skull damage is minimal
(Butler 1945, via Karger). `Intracranial()` takes a `Result`, the ids of the intracranial soft tissues and the
projectile mass.

### 8.1 Two pressures

The data fall into two groups that differ by a factor 5–10, and the model keeps them separate.

| Quantity | Meaning | Model | Label |
|---|---|---|---|
| `pWall` | pressure on the inner skull surface; drives indirect and concentric fractures | `pWall = 0.60 kPa/J · E_brain` | CALIBRATED, Dittmann 1989 (via Karger 1995): plexiglass head + 20 % gelatin, sub-calvarial pressure, .22 LR 75 kPa, 7.65 mm 96 kPa; both points within 6 % with one parameter |
| `pNear` | pressure near the projectile path; cavity collapse, ejection of brain tissue | `pNear = 76.2 · F_peak^1.323` (Pa, F in N) | CALIBRATED, Watkins 1988: dry human skull + 20 % gelatin, 6 mm steel spheres at 205 / 450 / 806 m/s → 75 / 430 / 2200 kPa |

- `E_brain` is the energy deposited in the listed brain tissues; `F_peak` the largest dE/dx in them.
- `pWall ∝ E_brain` follows from an incompressible closed volume: cavity volume (∝ energy) is reflected to the wall as
  pressure.
- Total energy is not a good predictor of `pNear` (in Watkins' 205 m/s shot most energy stays in bone, yet the path
  pressure is 75 kPa), so `pNear` is tied to the local peak dE/dx, the quantity that sets the cavity size.
- For the 20 % gelatin used in these calibrations σ = 5.79 MPa, inverse-solved from Maiden 2014.
- **Extrapolation flag:** `pNearExtrapolated` is set when `F_peak` exceeds 2266 N, the highest point of the Watkins
  calibration. Rifle and expanded-JHP values of `pNear` are then indicative only.

### 8.2 Indirect and explosive fracture probabilities

```
P_indirect  = logistic( ln(pWall / 120 kPa) / 0.2 )
P_explosive = logistic( ln(pWall / 250 kPa) / 0.2 )
logistic(x) = 1 / (1 + e^(−x))
```

- Indirect fractures: lines not connected to the entry defect, typically orbital roof, ethmoid plate, tegmen tympani
  (Karger; Klaue 1949 via Karger).
- Explosive comminuted ("bursting") fracture: same form, threshold 250 kPa.
- With `rng`, each event is drawn; without it, an event occurs if its probability is ≥ 0.5. An explosive fracture
  implies an indirect one.
- **All three numbers (120 kPa, 250 kPa, width 0.2) are ESTIMATE.** No source gives "fracture at this pressure" for a
  real skull. The 120 kPa threshold was placed inside the pistol `pWall` range because Karger describes orbital roof
  fractures as typical in handgun shots. The 250 kPa threshold was placed between pistols and rifles, motivated by a 2022
  synthetic-skull study that observed hydraulic bursting in 10 of 10 rifle shots. See §15 for why the original
  placement argument no longer holds with the current rifle calibration.

### 8.3 Radial and concentric fractures

Following Karger's distinction:

- **Radial (secondary) fractures** form at t = 0 by local energy transfer while the bone is perforated, before the
  pressure rises. For each non-ricochet bone event with plate energy `ΔE = ½ m (v_before² − v_after²) > 2.5 J`:

  ```
  count  = round( clamp(2 + 1.5 · ln(ΔE / 5 J), 0, 8) )
  length = min(8 cm, 0.004 m/√J · √ΔE)
  ```

  All coefficients ESTIMATE (visual).
- **Concentric (tertiary) fractures** form when `pWall` lifts the bone wedges between radials outward, starting from the
  inner table (Hart 2005). Only if an indirect fracture occurs:

  ```
  generations = clamp(1 + floor(log2(pWall / 120 kPa)), 1, 4)
  radius      = 0.6 · (longest radial length)
  time        = 2.5 ms
  ```

  Hart reports that the number of generations reflects velocity; the numerical relation is ESTIMATE. 2.5 ms is the 9 mm
  peak cavity time from Zhang 2005; its generalisation to all projectiles is ESTIMATE. The factor 0.6 is a hard-coded
  value without a label (treat as ESTIMATE).

The core returns counts, lengths, times and probabilities only; drawing fracture lines on a skull surface is left to
the caller.

---

## 9. Injury

### 9.1 Devitalized tissue: crush + stretch

Fackler's two mechanisms are computed separately (`AssessDamage`):

```
devitalized = max( ρ · V_crush,  (1 − 0.387) · k · E )  +  ρ · V_stretch
k = 0.34 g/J
```

- **k = 3.4·10⁻⁴ kg/J (0.34 g/J):** CALIBRATED, Jussila 2005 Table 7, the 11 non-deforming series (N = 99), N-weighted.
  The series range is wide: 0.12–0.78 g/J. The underlying criterion is the surgeon's subjective excision decision
  (Fackler's criticism of such data).
- **Cavity share 0.387:** Janzon & Seeman 1985. When the temporary cavity was suppressed with a plaster cast, excised
  tissue fell from 0.31 to 0.19 g/J (1 − 0.19/0.31 = 0.387).
- **Stretch zone.** When a cylindrical cavity opens to radius R, tissue initially at r0 moves to `√(r0² + R²)`, so its
  circumferential strain is `ε = √(1 + R²/r0²) − 1`. Tissue with ε above the tolerance ε_tol is counted as dead:

  ```
  r_s = √(R² − R0²) / √((1 + ε_tol)² − 1)
  V_stretch = ∫ π · (r_s² − a²) dx      (only where r_s² > a², a² = A/π)
  ```

  `R` is the peak cavity radius from §6 (gelatin-based, capped by `confineR`), `R0 = cavTolRadius`, `a` the crush
  channel radius. Computed only where `failStrain > 0`.
- **Muscle:** ε_tol = 3.87 and R0 = 0, CALIBRATED jointly to two Janzon & Seeman measurements (6 mm sphere cavity share
  0.387 and 0.33 g/J for the M16A1 series; the M16A1 velocity is not in the paper, 950 m/s was assumed). ε_tol is an
  effective parameter, not a material failure strain: the gelatin cavity is larger than the lethal stretch zone in
  muscle and ε_tol absorbs the difference. For muscle `r_s ≈ 0.21 R`.
- **Inelastic organs** (liver, spleen, kidney, heart, brain, fluid-filled and solid organs): ε_tol = 0.3 × muscle =
  1.161, so `r_s ≈ 0.52 R`. ESTIMATE. Thoma 2023 reports stellate tears in these organs extending to the size of the
  gelatin cavity with viable tissue between them; half that radius was taken as dead.
- **Lung:** ε_tol = 1.5 × muscle = 5.805 (ESTIMATE), giving `r_s ≈ 0.15 R` (computed from the formula).
- Bone tissues are skipped in `AssessDamage`.

### 9.2 Organ-bounded capacity

A layered phantom or a coarse 3D model can produce more dead tissue than an organ contains. `DamageLimits` maps each
tissue id to a group (`groupOf[id]`, −1 = unbounded) and gives each group a capacity in kg (`groupCapKg[g]`). If the
summed devitalized mass of a group exceeds its capacity, all members are scaled by the same factor `cap / sum`. Organ
fraction, laceration depth and AAST grade are then computed from the scaled values. Without limits the result is
unchanged.

The capacities are supplied by the caller. For orientation, the original application used these anatomical upper
bounds (ESTIMATE, textbook order): brain ~1.35 kg, one hemisphere 0.59, cerebellum / posterior fossa 0.15, brainstem
0.03, lung 0.55, heart 0.30, liver 1.5, spleen 0.15, kidney 0.15 kg; muscle, skin, gelatin and vessels unbounded.

### 9.3 AAST 2018 grading

For tissues with `aast` set (1 liver, 2 spleen, 3 kidney):

```
fraction        = min(1, devitalized / organMass)
laceration depth = (stops inside ? path : 0.5 · path) + √(devitalized / (ρ · π · path))
```

The first term is half the chord for a through path and the whole path if the projectile stops in the organ; the
second is the radius of a cylinder holding the dead tissue. Real depth would need the organ surface geometry; this is a
lower bound.

| Organ | Rule in code | Basis |
|---|---|---|
| Liver, spleen | depth < 1 cm → I; 1–3 cm → II; > 3 cm → III; fraction ≥ 0.25 → IV; fraction > 0.75 → V | Kozar 2018 (AAST); liver IV = parenchymal disruption 25–75 %, V > 75 %. For spleen the IV/V mapping is ESTIMATE |
| Kidney | depth ≤ 1 cm → II; > 1 cm → III; path through any tissue tagged `TagCollectingSystem` → at least IV | Kozar 2018 |

Organ masses (liver 1.5 kg, spleen 0.15 kg, kidney 0.15 kg, heart 0.30 kg) are ESTIMATE.

### 9.4 Head trajectory class and Baylor score

Brain tissues carry anatomical tags (`TagHemiL`, `TagHemiR`, `TagFrontal`, `TagVentricle`, `TagPosteriorFossa`,
`TagBrainstem`). `ClassifyHead` classifies the path:

| Class | Rule | Gressot 2014 Table 3 mortality |
|---|---|---|
| Posterior fossa / brainstem | any posterior-fossa or brainstem tissue hit | 75 % |
| Bifrontal | both hemispheres hit, but only frontal-tagged hemisphere tissue | 38.9 % |
| Bihemispheric | both hemispheres hit otherwise | 67.6 % |
| Unihemispheric | one hemisphere | 32.7 % |

`transventricular` is set if a ventricle-tagged tissue is hit (Gressot: 59 % vs 43.8 % for non-transventricular; the
difference was not significant, p = 0.17; the code returns only the flag).

Baylor score, only if age, GCS and pupil reactivity are all supplied:

```
score = (age > 35) + (GCS ≤ 4) + (pupils non-reactive) + trajectory points
trajectory points = 2 for posterior fossa or bihemispheric, else 0
group mortality: score 0–1 ≈ 25 %, 2 ≈ 50 %, 3–5 ≈ 75 %      (Gressot 2014)
```

These rates come from real patients after resuscitation; they are not derived from the simulated damage (§1). The
design notes also list, for torso wounds, published survival of 14–20 % for cardiac injuries (Asensio 1998, Buckman
1993) as a group statistic to be shown by the host application; the code does not compute it.

---

## 10. Bleeding

The bleeding model turns a shot result into bleeding sources and a blood-loss timeline. It is a model, not the course
of a real patient, and it produces no survival percentage.

### 10.1 Sources (`FindBleedingSources`)

Only tissues with `bloodFlow > 0` and a positive path produce a source.

**Large vessels** (`TagMajorArtery` or `TagMajorVein`): orifice flow

```
Q_orifice = Cd · A · √(2 p / ρ_blood),    Cd = 0.13,  ρ_blood = 1060 kg/m³
A = min( lumen area,  mean crush cross-section = V_crush / path )
p = MAP = 12 kPa (≈ 90 mmHg)               for arteries
p = 0.06 · MAP (≈ 5.4 mmHg)                for veins
Q = min( Q_orifice,  8 · Q_rest,  cardiac output )
limb arteries (TagMajorArtery and TagLimb):  Q = min(Q, 1.0 · Q_rest)
```

- `orificeCd = 0.13`: CALIBRATED to swine femoral-artery 6 mm punch-hole data [KB5] + [KB6] (MAP 65 mmHg, 45 s loss
  15.9–20.6 mL/kg, i.e. ~850–960 mL/min; `Cd·A·√(2p/ρ)` gives Cd ≈ 0.12–0.14). It is an effective coefficient that
  includes upstream resistance, not a physical orifice coefficient.
- `vesselFlowCapFactor = 8`: CALIBRATED; bleeding from a 6 mm femoral hole in swine is 7.7–9.4 times resting flow
  ([KB24] 102.55 mL/min resting; [KB5], [KB6]).
- Cardiac-output cap: ESTIMATE (physical bound; for aorta and vena cava the orifice and 8× limits would exceed it).
- `limbArteryInflowFactor = 1`: SOURCE (method) [KB37] p. 3, Eqs. 1–2: bleeding rate of a transected artery is taken as
  that artery's flow. Applies only to limb arteries, not to trunk vessels. Context: in [KB37] case 4 (gunshot
  transection of the left femoral artery) the time from injury to death was 20 min, and that paper's own model gives
  5.55–22.2 min to 40 % loss. The initial burst of the first seconds is not modelled (ESTIMATE). A punch hole leaves the
  back wall intact so the vessel cannot retract ([KB5] p. 323), whereas a full transection can retract and constrict;
  bleeding rate depends on hole size, pressure and clotting ([KB44]).

**Organs:** `Q = organBleedGain · fraction · Q_rest`, `organBleedGain = 0.5` (ESTIMATE, open item [K4]),
`fraction` = devitalized / organMass from §9. If the organ mass is unknown (fraction < 0), the source is zero: no hidden
assumption is made. Consequently muscle does not bleed unless a vessel is cut (known underestimate for limb wounds).

### 10.2 Timeline (`SimulateBleeding`)

```
dV/dt = Σ_i Q_i · √(MAP(t) / MAP0)
f     = lost / blood volume
MAP(t)/MAP0 = 1                                      if f ≤ 0.30
            = max(0, 1 − (f − 0.30) / (0.60 − 0.30))  otherwise
```

- Time step 1 s, horizon 24 h, samples every 30 s (`BleedingScenario`). The loop stops when MAP reaches zero
  (circulation stopped, model limit).
- Blood volume = 70 mL/kg × body mass (default 70 kg). SOURCE [K1] p. 48 (~7 % of body weight); same as [KB1] p. 307
  and [KB22] (70 mL/kg at BMI 22). Compared with the Nadler formula ([KB23], secondary transmission) the model is within
  1.6 % for a 70 kg / 1.75 m man, and 11–21 % too large for women and overweight people.
- `mapDropStart = 0.30`: SOURCE (qualitative) [K1] p. 50: systolic pressure changes little in class II and falls
  measurably in class III. The mapping from systolic to mean pressure is ESTIMATE.
- `mapZeroAt = 0.60`: ESTIMATE. [K1] describes class IV only qualitatively. Consistent with swine controlled stepwise
  haemorrhage, cardiac arrest at a median 57 % (45–65 %) loss [KB13]; not fitted.
- **Tourniquet:** at `tourniquetTime`, sources with `limb = true` stop. The timeline reports loss at tourniquet time and
  whether the model's shock threshold had already been crossed (`shockAtTourniquet`).

### 10.3 ATLS classes

| Output | Loss fraction | Label |
|---|---|---|
| `tClassII` | ≥ 15 % | SOURCE [K1] Table 3-1 p. 49 (data of the table: Mutschler 2013) |
| `tClassIII` | ≥ 30 % | SOURCE [K1] Table 3-1 |
| `tClassIV` | ≥ 40 % | SOURCE [K1] Table 3-1 |
| `tShock` | ≥ 30 % (start of class III) | SOURCE [K1] p. 50 (class III is the smallest loss that consistently lowers systolic pressure). Mapping Kragh 2009's shock definition (weak or absent radial pulse) to this threshold is ESTIMATE |

ATLS gives class I < 15 %, II 15–30 %, III 31–40 %, IV > 40 %; the code uses `≥` at 15, 30 and 40 %.

### 10.4 Not modelled

Compensation, vasospasm, clotting and fluid therapy; pericardial tamponade (heart bleeding is assumed to escape);
intracranial bleeding (brain tissues have no organ mass); haemothorax or haemoperitoneum as separate compartments;
non-vascular muscle bleeding; bleeding from closed fractures (ATLS p. 51 gives up to 750 mL for tibia or humerus and
~1500 mL for femur fractures, noted as a future source).

---

## 11. Multi-target, re-entry and carry state

### 11.1 Re-entry within one body (single result)

When the projectile leaves tissue (`Sample::t == nullptr`) and `Options::maxAirGap > 0`, the core searches along the
current direction in steps of `airProbe = 2 mm` up to `maxAirGap`, refines the boundary by bisection (12 iterations) and
continues from there (for example forearm → abdomen). On re-entry the previous-region pointer is reset, so the skin
threshold, the ricochet test and bone events apply again. Yaw, direction, mass, expansion and fragmentation carry over.
Everything stays in one `Result`; `Result::segments` lists each continuous tissue segment (entry and exit points, path
positions, velocities), i.e. the number of entry and exit wounds. `maxAirGap = 0` (default) gives the old behaviour (stop
at the first exit). `maxAirGap` is a search limit, not a physical constant.

### 11.2 Separate targets (chained results)

`Result::endState` (`CarryState`) holds velocity, mass, yaw, diameter, expansion ratio and expansion path, Cd multiplier,
nose type, fragmentation flag and expansion decision. Passing it as `Options::carry` for the next target makes that
target start from this state: `E0` of the second target equals `Eend` of the first. Using the same `fragRoll` and
`yawAzimuth` for every target of one shot keeps the shot consistent.

### 11.3 Assumptions in air (ESTIMATE)

Velocity, direction and yaw are constant in air; there is no exterior ballistics. The design notes justify this with a
rough estimate (air density 1.2 kg/m³; nose-forward Cd ≈ 0.35 of McCoy 1999 order; side-on cylinder Cd ≈ 1.2 of Hoerner
1965 order): a 9 mm FMJ loses ~0.17 %/m nose-forward and ~1.1 %/m side-on (≤ 0.1 % in a 10 cm gap; 0.7–4.4 % over
4 m); a 5.56 M193 ~0.13 %/m and ~2.5 %/m (0.5–10 % over 4 m). Negligible inside a body, measurable between separate
targets. The gelatin-calibrated Cd values are never used in air. A projectile that leaves tissue tumbling re-enters
tumbling, which yields the large, irregular atypical re-entry wound described in the literature.

---

## 12. Forensic helper models

These are rule-based models for forensic teaching. They are **not coupled to the projectile physics** and do not touch
the calibration constants. Each constant is labelled in the code; distribution **shapes** (normal, triangular, uniform)
are generally ESTIMATE while means, SDs and limits come from sources.

### 12.1 Cartridge-case ejection (`wb::casing`)

Angle θ is measured from the firing direction towards the shooter's right (0 forward, 90 right, 180 rear, −90 left);
distance r from the muzzle's ground projection, in metres. Sampling is deterministic from a seed (splitmix64, Box–Muller
normals; truncated normals are re-drawn up to 64 times, then clamped to the mean).

| Case | Model | Source |
|---|---|---|
| Pistol, normal grip | θ ~ N(139°, 22°); r ~ truncated N(2.38, 0.80) m in [0.57, 5.85] m | SOURCE [KM2] pp. 19–20 (8 pistols, N = 700); normal shape [KM35] p. 8 (one pistol); truncation ESTIMATE |
| Rifle | 94 %: θ ~ truncated N(34°, 20°) in [0°, 90°]; 6 %: θ uniform 90°–120°; r triangular 1.9 – 6.2 – 9.0 m | 94 % right-front and r limits / mean 5.7 m SOURCE [KM7]; θ mean/SD SOURCE [KM34] (only .22 LR; transfer to 7.62×39 ESTIMATE); triangular shape and 90–120° range ESTIMATE. The truncated distribution gives a sample mean of 35.8° |
| One hand, canted | 29.2 % right-rear [90°, 180°], rest uniform over the other 270°; r ~ N(1.4, 0.6) in [0.09, 4.20] m | SOURCE [KM2] pp. 20–21 (29.2 %, limits); 1.4 / 0.6 midpoint of quartiles (computed); uniform arc ESTIMATE |
| Moving shooter | θ ~ N(161°, 58°); r ~ N(1.13, 0.55) in [0.18, 3.64] m | SOURCE [KM2] pp. 24–25; 0.55 computed; shape ESTIMATE |
| Canted 90° right | r uniform 0–0.5 m | "at the feet" SOURCE [K10] p. 261 (qualitative); 0.5 m ESTIMATE |
| Canted 90° left | θ mirrored | — |
| Muzzle slightly down | θ − 28°, SD × 0.7, r × 0.89 | SOURCE [KM35] pp. 6, 8 (computed; one pistol, generalisation ESTIMATE) |
| Muzzle down (≥ 45°) | θ − 45° | direction SOURCE [K10] pp. 253, 258 (qualitative); 45° ESTIMATE |
| Push forward | + 0.6–3.0 m in firing direction (uniform) | SOURCE [K10] p. 260; uniform ESTIMATE |
| Loose grip | r × 0.5; 10 % stoppage (case stays in the gun) | qualitative SOURCE [K10] pp. 250, 260; numbers ESTIMATE |
| No magazine | 80 % of cases drop from the magazine well: r 0–0.3 m, θ uniform | case report SOURCE [KM5] pp. 1, 3; 80 % and 0.3 m ESTIMATE |
| Manual action | only if extracted by hand: within 0–1 m of the shooter | SOURCE [K10] p. 262 (qualitative); 0–1 m ESTIMATE |
| Revolver, caseless | no case ejected (stays in cylinder) | SOURCE [K10] p. 262 |
| Water | case lost | — |

`Zone()` returns the plausible landing sector(s): mean ± 3 SD for normal distributions (`zoneSigma = 3`, ESTIMATE),
the limits for truncated ones. `InZone()` tests a point.

### 12.2 Range of fire (`wb::rof`)

Distance `d` is muzzle-to-skin in cm.

| Class | Condition |
|---|---|
| Contact | d ≤ 0 (the core treats d ≤ 0 as contact; a 0.3 cm tolerance constant `contactTolCm` exists for callers rounding geometry, ESTIMATE) |
| Near contact | d < 1 cm (SOURCE [K8] pp. 62, 117, pistol; transfer to rifles ESTIMATE) |
| Close | d ≤ soot threshold: pistol 20 cm (intersection of source ranges, choice ESTIMATE: [K8] p. 65, [K10] p. 93, [KM13], [KM17]); revolver 25 cm (SOURCE [K8] p. 65, [KM17]); rifle 30 cm (SOURCE [KM11], [KM25]). Barrel modifier for handguns: short −5 cm, long +5 cm (SOURCE [K8] p. 65) |
| Intermediate | d ≤ stippling threshold D: flake powder 60, flattened ball 90, ball 105 cm (SOURCE [K8] p. 120 Table 5.1, p. 126); rifle 90 cm (SOURCE [KM11], [KM15], [KM25]) |
| Distant | otherwise |

A suppressor shifts close → intermediate and intermediate → distant (direction SOURCE [K8] pp. 68, 122; "one class"
ESTIMATE). Weapons without propellant residue (`Weapon::None`) are distant unless in contact.

Findings per class: contact → burn, soot in track, muzzle imprint with probability 0.83 (SOURCE [KM24] pp. 4–5, head;
same frequency on the body ESTIMATE); near contact → wide soot and burn; close → soot + stippling; intermediate →
stippling; distant → abrasion ring, plus 0–3 loose unburned grains if d ≤ 6 m (distance SOURCE [K8] pp. 122–123,
[K10] p. 90; 0–3 and 6 m ESTIMATE).

Measurements:

```
soot halo diameter (pistol):   d ≤ 2 cm: 2 cm;  2–3 cm: 2 → 9 cm;  3 cm → threshold: 9 → 0 cm  (linear)
soot halo diameter (revolver): 2 → 10 cm at 3 cm; 10 → 2 cm at 15 cm; 2 → 0 cm at threshold
soot halo diameter (rifle):    pistol rule with the distance axis divided by 1.5
stipple diameter = 1 cm + 0.25 · d
stipple density  = N0 · exp(−(d / d0)²),  d0 = D / 2,  N0 = 1 (flake), 2 (flattened ball), 3 (ball)
```

Soot course SOURCE [K8] p. 66; 9 cm at 3 cm SOURCE [KM17] (fabric); revolver points SOURCE [KM17]; starting value,
linearity, rifle axis factor (cf. [KM11] "twice" at threshold), stipple diameter (sole basis [KM17]), density ratios and
d0 ESTIMATE; density ordering SOURCE [K8] pp. 123–124 (qualitative).

Modifiers: clothing (soot goes to clothing; stippling survives ≤ 2 layers for ball / flattened ball powders, 10 % at 3
layers, none at 4+; flake powder through ≥ 1 layer only if d ≤ 5 cm; SOURCE [K8] pp. 122, 127; 10 % and 5 cm ESTIMATE);
hairy scalp (soot / stippling visible in 76 % at d ≤ 5 cm, 36 % at 5–15 cm, none beyond; SOURCE [KM26]; band limits
ESTIMATE); palm (no abrasion ring, SOURCE [K8] pp. 64, 78; stippling becomes embedded grains).

Not modelled: post-mortem shots, CO testing, microscopy, test-firing mechanics.

### 12.3 Shotgun pattern (`wb::shotgun`)

Pattern diameter = mean of the two largest pellet-to-pellet spans along two roughly perpendicular axes, strays excluded
(SOURCE [KM41] p. 85 "PD"; [KM42] p. 211; [KM36] p. 989).

**Reference table** (SOURCE [KM41] Alfonsi 1984, Table 3, 00 column): Winchester-Western Super X 12/70, 9 × 00 buckshot
(mean 8.30 mm, 3.37 g), 70 cm barrels, 5 shots per distance × choke, paper target; mean ± SD in cm.

| Distance (m) | Cylinder | Half choke | Full choke |
|---|---|---|---|
| 5 | 7.20 ± 0.89 | 5.10 ± 1.26 | 5.40 ± 0.94 |
| 10 | 18.25 ± 3.56 | 10.70 ± 2.58 | 9.50 ± 2.69 |
| 15 | 24.90 ± 4.52 | 17.45 ± 3.45 | 13.95 ± 2.64 |
| 20 | 35.00 ± 8.51 | 24.30 ± 7.48 | 18.70 ± 4.68 |
| 30 | 60.55 ± 15.64 | 32.55 ± 8.52 | 37.30 ± 7.91 |
| 40 | 81.25 ± 26.48 | 46.75 ± 13.06 | 44.40 ± 13.66 |

Rules:

- d ≤ 1 m: single mass, one hole, 2.5 ± 0.25 cm (range 2.0–3.0). SOURCE [KM36] Tables 6–8; [KM42] Table 1 p. 212 and
  p. 214; [KM44]. The SD is computed so that ±2 SD spans 2.0–3.0 cm.
- 1–5 m: linear from the single-mass point to the 5 m table point (computed; no 00 data between 1 and 5 m).
- 5–40 m: linear between table points. There is no general formula; linearity is supported by [KM41] Table 5
  (r 0.988–0.997), [KM42] Table 2 (R 0.98–1.00), [KM43] p. 105 (< 20 m), [K10] p. 289. SDs are interpolated the same way.
- Beyond 40 m the last segment is extended (ESTIMATE; growth accelerates beyond 20 m per [KM43] p. 105, so this is a
  lower bound).
- **Inverse:** `DistanceFromDiameter` returns the range of distances (1 cm steps, 0–40 m) whose band mean ± k·SD
  contains the measured diameter; `bandK = 2` (ESTIMATE). `openHigh` flags a range that hits the 40 m search limit.
  Report format is a range (SOURCE [K10] p. 290; [KM41] p. 83: estimates from few holes are unreliable). The SD comes from
  5 shots; a single-pattern prediction interval is wider (computed: t(4; 0.975) · √(1 + 1/5) ≈ 3.0 SD).
- The table is valid only for the same gun, choke and load ([KM42] p. 215; [KM36] p. 992); with an unknown choke the
  estimate can be entirely wrong ([KM41] p. 90).
- **Oblique impact:** major axis = minor / sin α, α the angle between trajectory and surface (SOURCE [K10] pp. 290–292;
  [KM42] p. 215; [KM43] p. 115); `AngleFromAxesDeg` inverts it (sin u = W / L, [KM47]). A low pellet count alone also
  lowers the axis ratio: for perpendicular shots the single-pattern minor/major ratio falls to 0.80 at 5 m and
  0.59–0.63 at 15–20 m ([KM42] Table 1).
- **Pellet placement** (`Pattern`): 2D Gaussian, σ = diameter / 3. Shape SOURCE (qualitative) [KM39] pp. 205, 210;
  [KM43] pp. 118, 121. Ratio computed: for 9 pellets the expected range of a normal sample is 2.97 σ per axis
  (coefficient of variation of the two-axis mean 0.19; [KM41] Table 3 has SD/mean 0.12–0.26).
- **Stray pellets:** default 0. If requested, placed at 0.70–0.85 diameters from the centre, uniform direction. Computed
  from [KM45] Boyer 1989 Table 2 (12 × 00, 50.8 cm cylinder, 6.1–12.2 m, 22 valid shots): calling the outermost pellet a
  stray when it is ≥ 1.35 × as far as the next (criterion ESTIMATE) gives strays in 5 of 22 shots (`strayRoundFraction`,
  information only), at 0.70–0.82 diameters; farthest observed 15.25 cm at 10.7 m. An 8-pellet 00 load gives fewer
  fliers and a tighter pattern ([KM48], qualitative); that such a load stays within the 9-pellet band is ESTIMATE.
- **Independent check:** Çelikel 2012 [KM46] Table 2 (70 cm unchoked barrel, 7.5 mm shot, 5 shots) means at 1 / 2 / 3 /
  5 m (2.65 / 3.56 / 5.80 / 8.04 cm) fall inside the model's cylinder band (±2 SD). This was checked in the original
  project's test suite, not in `validate`.

### 12.4 Body fall trajectory

```
T = √(2 H / g),   g = 9.8 m/s²
V = max(0, D − d) / T
```

H fall height, D horizontal distance of the landing point, d take-off allowance (centre of mass ~0.5 m from the edge,
up to ~0.7 m in a launch). SOURCE Cross 2006 pp. 3–4; air resistance neglected for exits below ~10 m/s. The exit angle is
not known at a scene, so the answer is a speed range over d, not a single value. Worked example from Cross Table 1: H =
29 m, T = 2.433 s, horizontal 11.8 m → ~4.5 m/s. Below ~2 m/s pushing and jumping cannot be distinguished (Cross p. 1);
the model does not judge intent.

---

## 13. Parameter tables

### 13.1 Tissue presets

English name strings as used by the library. The Turkish source names are given for traceability. ρ in kg/m³, σ in MPa,
e0 in J/mm², organ mass in kg, flow in mL/min, lumen in mm. "–" = 0 / not set. ε_tol is `failStrain`.

| Name | Preset | Turkish source name | ρ | σ | Elastic | ε_tol | Organ mass | Flow | Lumen | Other | Label and source |
|---|---|---|---|---|---|---|---|---|---|---|---|
| gelatin | `Gelatin10()` | jelatin | 1040 | 2.66 | yes | – | – | – | – | 10 %, 4 °C | σ CALIBRATED (Jussila 2004 BB line, with cdSphere); ρ literature value, no specific citation |
| skull_vault | `SkullVault()` | kafatasi | 1800 | 68 | no | – | – | – | – | bone, e0 0.17, bevels | σ, e0 CALIBRATED (DiMaio 2015); ρ ESTIMATE |
| thin_bone | `ThinBone()` | ince_kemik | 1800 | 68 | no | – | – | – | – | bone, e0 0.17, no bevel | as skull_vault; no bevel SOURCE (Quatrehomme & İşcan 1997) |
| skin | `Skin()` | deri | 1100 | 4.4 | yes | – | – | – | – | e0 0.19 | e0 CALIBRATED (Jussila 2005 Table 5; range Kerkhoff 2025); ρ, σ ESTIMATE |
| muscle | `Muscle()` | kas | 1060 | 4.4 | yes | 3.87 | – | – | – | R0 = 0 | σ CALIBRATED (inverse of Maiden 2014 J/m, 37 °C); ε_tol, R0 CALIBRATED (Janzon & Seeman 1985); ρ unlabelled |
| liver | `Liver()` | karaciger | 1060 | 4.1 | no | 1.161 | 1.5 | 1350 | – | AAST liver, stellate | σ CALIBRATED (Maiden 2014); flow SOURCE [KB1] p. 206 Table 17-1; ε_tol, mass ESTIMATE |
| spleen | `Spleen()` | dalak | 1060 | 5.9 | no | 1.161 | 0.15 | 150 | – | AAST spleen, stellate | σ CALIBRATED (Maiden 2014); flow SOURCE [KB2] (3 % of cardiac output); ε_tol, mass ESTIMATE |
| kidney | `Kidney()` | bobrek | 1050 | 4.8 | no | 1.161 | 0.15 | 550 | – | AAST kidney, radial | σ CALIBRATED (Maiden 2014); flow (one kidney) SOURCE [KB1] p. 206 (both 1100); ε_tol, mass ESTIMATE |
| heart | `Heart()` | kalp | 1060 | 2.2 | no | 1.161 | 0.30 | 5000 | – | – | σ CALIBRATED (Maiden 2014); flow = cardiac output (design decision); ε_tol, mass ESTIMATE |
| femoral_artery | `FemoralArtery()` | femoral_arter | 1060 | 4.4 | yes | – | – | 350 | 8 | major artery, limb | flow SOURCE range 284–371 [KB4]; 351–380 supine [KB38]; 332 ± 104 [KB39]; lumen ESTIMATE (human CFA 8.2–9.8 [KB3]); σ ESTIMATE |
| aorta | `Aorta()` | aort | 1060 | 4.4 | yes | – | – | 5000 | 25 | major artery | lumen SOURCE [KB35] Table 32 (ascending 26.0 / 24.7 mm m/f); flow SOURCE [KB34] (4.4 ± 1.2 L/min ascending); single segment ESTIMATE; σ ESTIMATE |
| vena_cava | `VenaCava()` | vena_kava | 1060 | 4.4 | yes | – | – | 3000 | 22 | major vein | lumen, flow ESTIMATE (only infrarenal measured: 23.6 ± 5.4 mL/s ≈ 1.4 L/min [KB33]) |
| carotid_artery | `CarotidArtery()` | karotis | 1060 | 4.4 | yes | – | – | 470 | 6.3 | major artery | lumen, flow SOURCE [KB32] Table 1 (6.3 ± 0.9 mm, 470 ± 120 mL/min, one side) |
| cancellous_bone | `CancellousBone()` | sungerimsi_kemik | 1200 | 10 | no | – | – | – | – | no bone event | ESTIMATE |
| cartilage | `Cartilage()` | kikirdak | 1100 | 8 | yes | 3.87 | – | – | – | – | ESTIMATE |
| hollow_viscus | `HollowViscus()` | ici_bos_organ | 1030 | 3.5 | yes | 3.87 | – | – | – | tube tear | ESTIMATE |
| fluid_filled_organ | `FluidOrgan()` | sivi_dolu_organ | 1010 | 1.0 | no | 1.161 | – | – | – | stellate | ESTIMATE |
| solid_organ | `SolidOrgan()` | solid_organ | 1050 | 4.1 | no | 1.161 | – | – | – | stellate | ESTIMATE (liver-like) |
| fat | `Fat()` | yag | 920 | 1.5 | yes | 3.87 | – | – | – | – | ESTIMATE |
| airway | `Airway()` | hava_yolu | 1.2 | 0 | yes | – | – | – | – | air | ESTIMATE |
| artery | `Artery()` | atardamar | 1060 | 4.4 | yes | – | – | caller | caller | major artery | ESTIMATE; lumen and flow must be set by the caller (default 0 → no bleeding source) |
| vein | `Vein()` | toplardamar | 1060 | 4.4 | yes | – | – | caller | caller | major vein | as artery |
| lung | `Lung()` | akciger | 400 | 2.8 | yes | 5.805 | – | – | – | tube tear | ρ SOURCE (range): specific gravity 0.4–0.5 [KA35] p. 567, 0.13–0.75 [KA14]; σ CALIBRATED (Maiden 2014); ε_tol ESTIMATE |
| brain | `Brain()` | beyin | 1040 | 2.66 | no | 1.161 | – | – | – | – | ρ, σ = gelatin (ESTIMATE; Jussila 2005: retardation similar to muscle, very low strength); ε_tol ESTIMATE |

Notes:

- `cavTolRadius` (R0) is 0 for every preset.
- The organ σ values were inverse-solved from Maiden 2014 J/m values for a BB at 37 °C with the sphere Cd of gelatin.
  They come from a single BB / velocity point; the relative ordering is more reliable than the absolute values. Maiden's
  J/m: fat 183.6, spleen 141.3, kidney 126.7, muscle 120.9, liver 115.9, lung 97.4, heart 90.1, gelatin (4 °C) 98.8
  (which inverts to 2.9 MPa versus the calibrated 2.66 MPa, a 9 % difference that indicates the error margin).
- The voxel-anatomy tissues (cancellous bone to vein) are textbook-order estimates and are not used in any calibration
  test.
- Spinal cord uses brain parameters in the original application and does not enter the intracranial calculation.
- Tags (`ETag`): `TagMajorArtery`, `TagMajorVein`, `TagLimb`, `TagCollectingSystem` and the head tags of §9.4 are
  assigned by the caller where the preset does not set them.

### 13.2 Core constants (`wb::Constants`)

| Constant | Value | Label | Source / note |
|---|---|---|---|
| `cdSphere` | 0.25 | CALIBRATED | Jussila 2004 BB depth line (with gelatin σ) |
| `cdRound` | 0.25 | ESTIMATE | assumed ≈ sphere cap |
| `cdFlat` | 0.38 | ESTIMATE | |
| `cdSpitzer` | 0.09 | CALIBRATED | Jussila 2005 Table 7, pig thigh, four 7.62×39 series, jointly with Lg 6.3 cm |
| `cdHP` | 0.38 | ESTIMATE | opened tip ≈ flat face |
| `cdSide` | 0.58 | CALIBRATED | .38 LRN 52.5 cm (Ragsdale, secondary) + Keys 2015 E15, jointly with Lg 4.75 cm |
| `cdBase` | 0.38 | ESTIMATE | |
| `pCav` | 3.3·10⁵ Pa | CALIBRATED | Keys 2015, 9 mm FMJ peak cavity ≈ 10 cm |
| `kLift` | 1.75 | CALIBRATED | Kerkhoff 2023, 6.55° at 23.5 cm |
| `rhoRef` | 1040 kg/m³ | definition | density at which Lg is defined |
| `sideAreaFactor` | 0.9 | ESTIMATE | side projection 0.9·d·L (ogive approximation) |
| `fragYaw` | π/3 (60°) | ESTIMATE | yaw at which fragmentation occurs |
| `boneYawKickMax` | 10° | ESTIMATE | direction Karger 1995, magnitude unsourced |
| `bevelLogMu` | 0.650 | SOURCE | Quatrehomme & İşcan 1998 Table 3 (n = 35) |
| `bevelLogSd` | 0.502 | SOURCE | same |
| `exitBevelProb` | 2/3 | SOURCE | Quatrehomme & İşcan 1997 |
| `fragLargeCount`, `fragSmallCount` | 3, 8 | ESTIMATE | visual |
| `fragLargeMassShare` | 0.6 | ESTIMATE | visual |
| `fragLargeSpeed`, `fragSmallSpeed` | 0.3, 0.6 × post-plate speed | ESTIMATE | visual |
| `icpWallPerJ` | 600 Pa/J | CALIBRATED | Dittmann 1989 (via Karger 1995), two points within 6 % |
| `icpNearA` | 76.2 Pa·N^−b | CALIBRATED | Watkins 1988, power law in peak dE/dx |
| `icpNearB` | 1.323 | CALIBRATED | same |
| `pIndirect50` | 120 kPa | ESTIMATE | 50 % threshold, indirect fracture |
| `pExplosive50` | 250 kPa | ESTIMATE | 50 % threshold, explosive fracture |
| `pLogWidth` | 0.2 | ESTIMATE | logistic width on ln p |
| `icpNearFMaxCal` | 2266 N | calibration limit | highest peak dE/dx in the Watkins fit |
| `radialRefEnergy` | 5 J | ESTIMATE | radial count = 2 + 1.5·ln(ΔE/ref) |
| `radialLenPerSqrtJ` | 0.004 m/√J | ESTIMATE | radial length ∝ √ΔE, max 8 cm |
| `concentricTime` | 2.5 ms | SOURCE / ESTIMATE | Zhang 2005 9 mm peak cavity time; generalisation ESTIMATE |
| `devitPerJ` | 3.4·10⁻⁴ kg/J | CALIBRATED | Jussila 2005 Table 7, 11 non-deforming series (N = 99); range 1.2–7.8·10⁻⁴ |
| `cavityShareMuscle` | 0.387 | SOURCE | Janzon & Seeman 1985 (0.31 → 0.19 g/J) |

Related constants outside the struct:

| Constant | Value | Label | Source / note |
|---|---|---|---|
| `kFailStrainMuscle` | 3.87 | CALIBRATED | Janzon & Seeman 1985 (two measurements) |
| `kFailStrainInelastic` | 0.3 × 3.87 | ESTIMATE | Thoma 2023 (qualitative) |
| `kCavTolElastic` (R0) | 0 | CALIBRATED | best fit; R0 > 0 incompatible with the two Janzon measurements |
| `kYawPistolRound` | 0.0475 m | CALIBRATED | with `cdSide` |
| `kYawRifle556` | 0.04 m | CALIBRATED (single point) | Jussila 2005 Table 7, Berlin M193 series, 111 mm, 211 J |
| `kYawRifle762x39` | 0.063 m | CALIBRATED | Jussila 2005 Table 7, four 7.62×39 series (80–203 mm) |
| `ProjectileParams::psi0` default | 2° | SOURCE (range) | Fackler 1987: 1–3° |
| `Options::dx` | 0.25 mm | numerical | |
| `Options::maxLen` | 2 m | numerical | safety limit |
| `Options::airProbe` | 2 mm | numerical | re-entry search step |
| `Options::maxAirGap` | 0 | numerical | re-entry disabled by default |

### 13.3 Bleeding constants (`wb::BleedingConstants`)

| Constant | Value | Label | Source / note |
|---|---|---|---|
| `bloodVolumePerKg` | 70 mL/kg | SOURCE | [K1] p. 48; [KB1] p. 307; [KB22]; Nadler comparison [KB23]; inter-individual variability [K3] open |
| `classII`, `classIII`, `classIV` | 0.15, 0.30, 0.40 | SOURCE | [K1] Table 3-1 p. 49 (data: Mutschler 2013) |
| `shockFraction` | 0.30 | SOURCE / ESTIMATE | [K1] p. 50; Kragh 2009 mapping ESTIMATE |
| `cardiacOutput` | 5 L/min | SOURCE | [KB1] p. 174 (~5000 mL/min); range 5–6.7 L/min [KB2] |
| `organBleedGain` | 0.5 | ESTIMATE | [K4] (open, no source) |
| `mapDropStart` | 0.30 | SOURCE (qualitative) | [K1] p. 50; systolic → mean ESTIMATE |
| `mapZeroAt` | 0.60 | ESTIMATE | consistent with [KB13] (median 57 %, 45–65 %); not fitted |
| `orificeCd` | 0.13 | CALIBRATED | [KB5] + [KB6]; [KB8] agrees, [KB7] does not (~2.4× lower measurement) |
| `meanArterialPressure` | 12 kPa (≈ 90 mmHg) | SOURCE (derived) | [KB1] p. 188: MAP ≈ 60 % diastolic + 40 % systolic, ~96 mmHg for 120/80; 90 mmHg kept (√ effect on flow 3 %) |
| `venousPressureFraction` | 0.06 (≈ 5.4 mmHg) | SOURCE | [KB1] p. 188: small peripheral veins 4–6 mmHg |
| `vesselFlowCapFactor` | 8 | CALIBRATED | [KB24], [KB5], [KB6]: 7.7–9.4 × resting flow |
| `limbArteryInflowFactor` | 1 | SOURCE (method) | [KB37] p. 3 Eqs. 1–2; flow value [KB4], [KB38], [KB39] |
| `dt` | 1 s | numerical | |
| blood density in `VesselOrificeFlow` | 1060 kg/m³ | hard-coded | |

### 13.4 Projectile presets

| Preset | d (mm) | m | L (mm) | v (m/s) | Nose | Lg | Other |
|---|---|---|---|---|---|---|---|
| `SteelBB(v)` | 4.5 | steel sphere (7850 kg/m³) | 4.5 | v | sphere | – | ψ0 = 0 |
| `Lrn38()` | 9.07 | 158 gr | 0.73 in | 304.5 | round | 4.75 cm | |
| `Fmj9(v=360)` | 9.01 | 124 gr | 15.5 | 360 | round | 4.75 cm | |
| `Sig357Fn()` | 9.02 | 125 gr | 14.5 | 410 | flat | ∞ | |
| `Jhp9()` | 9.01 | 124 gr | 15.5 | 350 | round → HP | ∞ | expansion 1.6×, vMin 250 m/s, 20 mm |
| `Fmj45()` | 11.48 | 230 gr | 17 | 255 | round | 4.75 cm | |
| `M193()` | 5.69 | 55 gr | 19 | 960 | spitzer | 4.0 cm | fragmentation v50 760, w 40, mass loss 0.4, Cd × 1.8 |
| `Fmj762x39()` | 7.92 | 123 gr | 26 | 715 | spitzer | 6.3 cm | |

Lg = ∞ for flat-nosed and expanding bullets follows Keys 2015 and Gaylord 2013 (qualitative).

---

## 14. Calibration and validation

All numbers below are printed by the validation program (`validate`) with the current constants. The program prints 90
pass/fail checks and 23 information lines; all 90 checks pass. CALIBRATED checks only confirm that the fit is still in
place; VALIDATION checks are the evidence; CONSISTENCY checks test logic.

### 14.1 Steel sphere in 10 % gelatin (calibration)

4.5 mm steel BB. Reference: Jussila 2004 regression `l = 0.594 · v − 21.92 mm`, accepted band ±5 mm (Fackler 1985: 85 ±
5 mm at 180 m/s). Fitted parameters: gelatin σ and cdSphere.

| Impact velocity | Model depth | Jussila 2004 line | Accepted band |
|---|---|---|---|
| 120 m/s | 48.25 mm | 49.36 mm | 44.36–54.36 |
| 150 m/s | 67.25 mm | 67.18 mm | 62.18–72.18 |
| 180 m/s | 86.00 mm | 85.00 mm | 80–90 |
| 210 m/s | 104.00 mm | 102.82 mm | 97.82–107.82 |
| 250 m/s | 126.75 mm | 126.58 mm | 121.58–131.58 |

### 14.2 Gelatin: other calibration and validation checks

| Check | Model | Target | Label |
|---|---|---|---|
| .38 LRN 158 gr depth (Ragsdale / Datoc) | 52.77 cm | 50–55 | CALIBRATED |
| 9 mm FMJ energy in first 15 cm (Keys 2015) | 234.15 J | 220–246 | CALIBRATED |
| 9 mm FMJ peak cavity diameter (Keys 2015) | 10.02 cm | 9–11 | CALIBRATED |
| 9 mm FMJ deflection at 23.5 cm, 360 m/s (Kerkhoff 2023) | 6.56° | 5.7–7.4 | CALIBRATED |
| BB 180 m/s mean dE/dx, first 20 mm (Maiden 2014: 98.8 J/m) | 98.19 J/m | 88–110 | VALIDATION |
| BB 180 m/s mean dE/dx, first 30 mm (Maiden 2014: 89.6 J/m) | 93.15 J/m | 80–100 | VALIDATION |
| 9 mm FMJ deflection at 300 m/s (Kerkhoff: velocity-independent) | 6.46° | 5.7–7.4 | VALIDATION |
| 9 mm FMJ deflection at 420 m/s | 6.53° | 5.7–7.4 | VALIDATION |
| .38 LRN depth at 90° yaw ("tumbles towards the middle" of a 35.6 cm block) | 19.30 cm | 12–24 | VALIDATION (qualitative) |
| M193 depth at 90° yaw | 16.20 cm | 12–19 | CONSISTENCY ([KA19] MK262 flat block 15.3 ± 1.5 cm; [KA23] marked yaw onset ~12 cm; different bullets) |
| 7.62×39 depth at 90° yaw (data 17–22 cm) | 25.52 cm | – | information; does **not** match, see §15 |
| JHP / FMJ energy ratio, first 15 cm (Keys: expanding clearly superior) | 1.63× | 1.2–2.5 | VALIDATION (qualitative) |
| .357 SIG FN exits a 32 cm block (Keys) | 78.40 cm | 32–200 | VALIDATION (qualitative) |

Summary for 10 % gelatin (information):

| Projectile | Depth (cm) | E0 (J) | E 15 cm (J) | Peak cavity (cm) | at (cm) | Max yaw (°) | Crush (cm³) | Fragmented |
|---|---|---|---|---|---|---|---|---|
| BB 4.5 mm 180 m/s | 8.6 | 6 | 6 | 2.1 | 0.0 | 0 | 1.4 | – |
| .38 LRN 158 gr | 52.8 | 475 | 196 | 9.7 | 17.0 | 180 | 52.2 | – |
| 9 mm FMJ-RN 124 gr | 51.2 | 521 | 234 | 10.0 | 16.8 | 180 | 47.0 | – |
| .357 SIG FMJ-FN | 78.4 | 681 | 288 | 9.7 | 0.0 | 2 | 53.3 | – |
| 9 mm JHP 124 gr (1.6×) | 28.2 | 492 | 382 | 12.6 | 2.0 | 2 | 47.0 | – |
| .45 ACP FMJ 230 gr | 45.2 | 485 | 211 | 9.3 | 16.7 | 180 | 65.9 | – |
| 5.56 M193 55 gr | 29.3 | 1642 | 1229 | 31.2 | 14.0 | 176 | 17.9 | yes |
| 7.62×39 FMJ 123 gr | 90.4 | 2037 | 324 | 22.5 | 22.8 | 180 | 76.5 | – |

Deliberately not tuned: JHP depth and 5.56 depth. Fitting them to the FBI guideline or to hobby tests would be a
calibration to unmeasured numbers.

### 14.3 Bone and skin

| Check | Model | Target | Label |
|---|---|---|---|
| 5 mm vault perforation threshold (DiMaio 290–300 ft/s) | 89.99 m/s | 85–95 | CALIBRATED |
| 8 mm vault perforation threshold (DiMaio ~350 ft/s) | 106.74 m/s | 101–113 | CALIBRATED |
| 10 mm vault perforation threshold | 116.66 m/s | DiMaio: not perforated up to 140 m/s (3 shots) | information; does **not** match |
| Bone entry energy density e0 | 0.17 J/mm² | Kneubuehl 0.19–0.22 | information (same order) |
| .38 113 gr perforates 2 mm skin at 62 m/s, not at 54 m/s (DiMaio ≥ 58 m/s) | yes | yes | CALIBRATED |
| 7.62 mm at 800 m/s through femur (2 × 6 mm cortex): velocity loss (Kneubuehl 1994 via Jussila 2005: ~30 m/s) | 26.17 m/s | 10–60 | VALIDATION (qualitative; geometry ESTIMATE) |
| 9 mm FMJ 360 m/s ricochet onset on 6 mm vault | 81.50° | – | information; no source |

Head phantom (4 mm skin, 6 mm vault, 150 mm brain, 6 mm vault, 4 mm skin; geometry ESTIMATE; 300 Monte Carlo shots per
projectile with ψ0 ∈ [1°, 3°], random yaw azimuth and bone randomness). Comparison data: Quatrehomme & İşcan 1998 (17
entry/exit pairs: exit larger in 16; outer area ratio 1.14–5.76; ratio > 2 in 8/17 = 47 %).

| Projectile | Shots that exit | Exit/entry area ratio, median (target 1.14–5.76) | Exit > entry (target 80–100 %) | Ratio > 2 (data 47 %) |
|---|---|---|---|---|
| .22 LR | 8.00 % | 3.67× | 100.00 % | 100.00 % |
| 9 mm FMJ | 100.00 % | 2.70× | 100.00 % | 85.33 % |
| .38 LRN | 100.00 % | 3.06× | 100.00 % | 100.00 % |

Medians are inside the data range and exits are almost always larger (VALIDATION, passes). The share of ratios above 2
is too high (information; see §15).

### 14.4 Closed skull

| Check | Model | Target | Label |
|---|---|---|---|
| Watkins 6 mm 205 m/s path pressure (75 kPa) | 72.04 kPa | 52.5–97.5 | CALIBRATED |
| Watkins 6 mm 450 m/s path pressure (430 kPa) | 467.08 kPa | 301–559 | CALIBRATED |
| Watkins 6 mm 806 m/s path pressure (2200 kPa) | 2093.86 kPa | 1540–2860 | CALIBRATED |
| Dittmann .22 LR wall pressure (75 kPa) | 76.75 kPa | 63.75–86.25 | CALIBRATED |
| Dittmann 7.65 mm wall pressure (96 kPa) | 92.95 kPa | 81.6–110.4 | CALIBRATED |
| Watkins 3 mm 459 m/s path pressure (65 kPa) | 55.15 kPa | 39–91 | VALIDATION |
| Lazarjan 2015, 9 mm FMJ, sheep head: path pressure ≥ minimum for brain ejection (468 kPa bovine, 712 kPa sheep; velocity not in the paper, 360 m/s assumed) | 928.15 kPa | 468–5000 | VALIDATION (lower bound) |
| Zhang 2005, 9 mm 378 m/s, Sylgard block, wall pressure within factor 2 of 243 kPa (228–243 measured) | 234.33 kPa | 121.5–486 | VALIDATION (order of magnitude; different material) |
| Skull without brain: indirect fracture probability (Butler 1945) | 0.00 | 0–0.01 | VALIDATION (qualitative) |
| 5.56: explosive fracture probability | 0.97 | 0.8–1 | CONSISTENCY (2022 synthetic skull; threshold ESTIMATE) |
| Pistols: highest explosive fracture probability | 0.21 | 0–0.3 | CONSISTENCY (threshold ESTIMATE) |
| Watkins preliminary series ~250 J ("marked damage"): P(explosive) < 0.5 | 0.07 | 0–0.5 | CONSISTENCY (qualitative) [KA31] |
| Watkins preliminary series ~440 J ("very severe fragmentation"): P(explosive) > 0.5 | 0.57 | 0.5–1 | CONSISTENCY (qualitative) [KA31] |

Head phantom fracture summary (information; * = `pNear` outside the calibration range, dE/dx > 2266 N):

| Projectile | E_brain | pWall | pNear | P(indirect) | P(explosive) | Radials entry / exit | Concentric generations |
|---|---|---|---|---|---|---|---|
| .22 LR | 68 J | 41 kPa | 394 kPa | 0.00 | 0.00 | 4 / 5 | 0 |
| 9 mm FMJ | 213 J | 128 kPa | 2001 kPa | 0.58 | 0.03 | 5 / 6 | 1 |
| 9 mm JHP | 318 J | 191 kPa | 3722 kPa* | 0.91 | 0.21 | 6 / 6 | 1 |
| .38 LRN | 179 J | 107 kPa | 1766 kPa | 0.37 | 0.01 | 5 / 7 | 0 |
| .45 ACP FMJ | 182 J | 109 kPa | 1511 kPa | 0.38 | 0.02 | 6 / 7 | 0 |
| 5.56 M193 | 867 J | 520 kPa | 49354 kPa* | 1.00 | 0.97 | 5 / 8 | 3 |
| 7.62×39 FMJ | 328 J | 197 kPa | 5098 kPa* | 0.92 | 0.23 | 5 / 7 | 1 |

### 14.5 Muscle and devitalized tissue

Jussila 2005 Table 7 (pig thigh). The impact velocity is back-calculated from the published exit velocity and deposited
energy; fragmentation is disabled.

| Check | Model | Target | Label |
|---|---|---|---|
| 7.62×39 series "tsDpvth", 80 mm: Ed (data 128 J) | 125.06 J | 96–160 | CALIBRATED |
| 7.62×39 series "S309", 93 mm: Ed (139 J) | 151.04 J | 104.25–173.75 | CALIBRATED |
| 7.62×39 "Berlin", 154 mm: Ed (293 J) | 290.72 J | 219.75–366.25 | CALIBRATED |
| 7.62×39 "Albreht", 203 mm: Ed (692 J) | 669.87 J | 519–865 | CALIBRATED |
| M193 "Berlin", 111 mm: Ed (211 J) | 220.17 J | 158.25–263.75 | CALIBRATED (single point) |
| 6 mm steel sphere, 129 mm: Ed (400 J) | 345.71 J | 300–500 | VALIDATION (muscle σ from Maiden at 180 m/s, here at ~1000 m/s) |
| Janzon sphere: devitalized / energy (control 0.31 g/J) | 0.34 g/J | 0.24–0.40 | VALIDATION (partly overlapping data) |
| Janzon sphere: cavity share (0.387) | 0.38 | 0.35–0.42 | CALIBRATED |
| 9 mm FMJ in muscle: cavity share | 0.29 | – | information; see §15 |
| 9 mm FMJ: cavity share liver / muscle | 2.76× | > 1.2 | CONSISTENCY (Hollerman ordering; factor ESTIMATE) |
| 9 mm FMJ, 20 cm muscle: devitalized | 111.87 g | – | information |
| 9 mm FMJ, 20 cm liver: devitalized | 388.20 g | – | information |
| 7.62×39 662 m/s, 203 mm muscle: devitalized / energy | 0.32 g/J | 0.12–0.78 | VALIDATION (Jussila series range; Albreht 0.22, Berlin 0.78) |

### 14.6 Organ grading and head trajectory

| Check | Model | Target | Basis |
|---|---|---|---|
| 9 mm FMJ, 10 cm liver path: AAST grade | 3 | 3 | > 3 cm depth = III |
| 9 mm FMJ, 1.2 cm liver edge path: AAST grade | 2 | 1–2 | < 1 cm I, 1–3 cm II |
| Left + right hemisphere: bihemispheric mortality | 0.68 | 0.676 | Gressot Table 3 |
| Two frontal: bifrontal mortality | 0.39 | 0.389 | Gressot Table 3 |
| One hemisphere + ventricle: transventricular flag | 1 | 1 | – |
| Baylor score, age 40, GCS 3, no pupil reaction, unihemispheric | 3 | 3 | Gressot: 3 points ≈ 75 % |
| Posterior fossa mortality | 0.75 | 0.75 | Gressot Table 3 |

### 14.7 Bleeding

These are consistency tests and a small set of animal-data comparisons; there is no human validation data for bleeding
rates. All shots are a 9 mm FMJ through layered tissue; default body mass 70 kg.

| Check | Model | Target | Label |
|---|---|---|---|
| Femoral artery shot (3 cm muscle, 0.8 cm artery, 3 cm muscle): number of sources | 1 | 1 | only the vessel bleeds (muscle mass unknown) |
| Femoral initial bleeding rate | 350.00 mL/min | – | information; limited by limb inflow [KB37] |
| Femoral, no intervention: class III (shock) time | 4.20 min | – | information |
| Femoral, no intervention: class IV time | 5.75 min | – | information |
| Kauvar 2006: untreated major artery reaches class IV within 24 h | 0.10 h | 0–24 | CONSISTENCY |
| Conservation: sum of sources = total loss | 0.00 mL | 0–10⁻⁶ | CONSISTENCY |
| Kragh: tourniquet before the shock threshold → no shock | 0 | 0 | CONSISTENCY (mapping ESTIMATE) |
| Kragh: tourniquet after the shock threshold → shock | 1 | 1 | CONSISTENCY |
| After tourniquet the limb source stops (loss frozen) | 0.00 mL | 0–10⁻⁶ | CONSISTENCY |
| Early tourniquet (half the shock time): total loss | 735.00 mL | – | information |
| Liver shot (10 cm): number of sources | 1 | 1 | – |
| Liver 10 cm: initial rate | 73.03 mL/min | – | information (ESTIMATE parameters) |
| Liver: class III time | 20.13 min | – | information |
| Liver: tourniquet has no effect | 0.00 mL | 0–10⁻⁶ | CONSISTENCY |
| Heart 8 cm: initial rate | 936.32 mL/min | – | information (ESTIMATE; no tamponade) |
| Heart: class III time | 1.58 min | – | information |
| Muscle only: no source | 0 | 0 | no hidden assumption |
| Posterior fossa: dominant cause brain injury | 1 | 1 | Eastridge 2011 (classification) |
| T1: swine 6 mm femoral hole, 45 s, 37 kg, MAP 65 mmHg, 73 mL/kg (Kheirabadi 2009) | 18.08 mL/kg | 15.9–20.6 | CALIBRATED [KB5] + [KB6] |
| T1: Kumar 2024, 41.5 kg (16.3–17.5 ± 1 SD) | 16.12 mL/kg | 15.0–18.7 | VALIDATION (weak, n = 3) [KB8] |
| T1: Li 2016, 37.1 kg (measured 6.8–8.3) | 18.03 mL/kg | – | information; does **not** match [KB7] (~2.4× lower measurement); Cd not adjusted |
| T2: `mapZeroAt` vs Lervik 2021 (45–65 %) | 60.00 % | 45–65 | CONSISTENCY [KB13] (the parameter itself) |
| T3: liver 10 cm rate vs swine grade V upper order (16–24 mL/kg/min in the first 30 s, [KB14], [KB15]) | 1.04 mL/kg/min | 0–24 | CONSISTENCY (weak, upper bound only) |
| Femoral full transection within the 8 × resting-flow cap | 350.00 mL/min | 0–2800 | CONSISTENCY |
| Aortic transection does not exceed cardiac output | 2691.73 mL/min | 0–5000 | CONSISTENCY (physical bound) |
| T4: femoral full transection initial rate (limb inflow) | 350.00 mL/min | 0–1000 | CONSISTENCY [KB37], [KB38], [KB39] |
| T4: 62 kg femoral full transection, shock (30 %) time | 3.73 min | 3–6 | CONSISTENCY ([KB37]: 5.55–22.2 min to 40 %; [KB11]) |
| T4: 62 kg, class IV (40 %) time | 5.10 min | – | information ([KB37] case 4: model 5.55–22.2 min, actual 20 min) |

For the swine T1 tests only the orifice branch is used (the swine resting femoral flow is not in the model, so no cap
applies), with swine blood volume 73 mL/kg ([KB15]) and MAP 65 mmHg ([KB6] p. 452).

### 14.8 Re-entry and multi-target (conservation)

Phantom: skin 0.4 cm, muscle 7 cm, skin 0.4 cm, 10 cm air, skin 0.4 cm, muscle 40 cm (9 mm FMJ).

| Check | Model | Target |
|---|---|---|
| Air gap disabled: segments in the arm | 1 | 1 |
| Air gap disabled: exits | 1 | 1 |
| Arm → trunk: segments | 2 | 2 |
| Velocity constant in air, \|v_in(2) − v_out(1)\| | 0.00 m/s | 0–10⁻⁹ |
| Second entry point (x) | 17.80 cm | 17.75–17.85 |
| Arm segment path | 7.83 cm | 7.7–7.9 |
| Total path = sum of segment paths (difference) | 0.00 cm | 0–10⁻⁶ |
| First-segment exit velocity same with gap on/off | 0.00 m/s | 0–10⁻⁹ |
| Skin energy increases (extra skin passages) | 22.76 J | > 0 |
| Chain: E0(target 2) = Eend(target 1) | 0.00 J | 0–10⁻⁹ |
| Chain: yaw carried (max yaw in target 2 − final yaw of target 1) | 122.86° | ≥ 0 |
| Chain 15 + 15 cm muscle = single 30 cm (Eend difference) | 0.00 % E0 | 0–0.5 |
| JHP opened in target 1 | 1.60× | 1.59–1.61 |
| JHP stays open in target 2 | 1.60× | 1.59–1.61 |
| JHP at 200 m/s (below vMin) does not open in target 2 either | 1.00× | 1 |

---

## 15. Known limitations and open questions

### 15.1 Disagreements with data (not tuned away)

1. **DiMaio 10 mm vault point.** The model perforates 10 mm at 116.66 m/s; DiMaio observed no perforation up to 140 m/s
   (3 shots). Fitting all three thicknesses would need a 5th–6th power of thickness. A trial deformation model (lead
   flattening, yield strength ~20 MPa from DiMaio's 340 m/s tissue threshold) raised all thresholds together and still
   could not fit the three points (10 mm / 5 mm ratio ≤ 1.47 versus > 1.56 in the data). Possible causes: different skull
   region or diploë fraction, or a 3-shot sample. A cortical/diploë sandwich model is a candidate.
2. **Exit/entry bevel area ratio.** Ratios above 2 occur in 85–100 % of model shots versus 47 % in the data. Possible
   causes: no flattening of lead bullets at entry (which would enlarge the entry defect), brain yaw taken from gelatin,
   fixed 15 cm brain length.
3. **Pistol cavity in muscle (Fackler contradiction).** Fackler and Hollerman consider the handgun cavity an
   insignificant wounding factor in muscle; the calibrated model attributes ~29 % of dead muscle to it for a 9 mm FMJ. In
   the self-similar stretch field the dead area scales with R², i.e. with dE/dx. A tolerated radius R0 > 0 fitted the two
   Janzon measurements worse. Total devitalized mass is similar either way; only the attribution changes. A strain-rate
   dependent tolerance might resolve this, but there are no data.
4. **7.62×39 in gelatin.** After calibration to pig muscle, the 90° yaw depth in gelatin is 25.5 cm versus 17–22 cm in
   the data. A joint muscle + gelatin fit remains open.
5. **7.62×39 in the head.** The muscle-calibrated 7.62×39 deposits ~328 J in 15 cm brain and gets P(explosive) = 0.23,
   contradicting the 2022 synthetic-skull study (10/10 hydraulic bursting). The threshold was not forced; synthetic
   skulls may be weaker than real ones.
6. **5.56 M193 cavity.** Peak cavity diameter 31.2 cm in gelatin, above Hollerman's 10–25 cm. The post-fragmentation
   Cd multiplier (1.8, ESTIMATE) is probably too high.
7. **Swine bleeding data.** Li 2016 [KB7] measured about 2.4× less loss than the calibrated orifice model predicts for
   the same 6 mm model; Cd was not adjusted to it.

### 15.2 Unsourced or weakly sourced parts

- Fracture thresholds (120 / 250 kPa, width 0.2), radial count and length coefficients, concentric generation rule and
  the 0.6 radius factor. Real-skull pressure–fracture data are needed.
- **The rationale for `pExplosive50` is outdated.** The code comment and the design notes place 250 kPa between "pistols
  ≤ ~190 kPa" and "rifles ≥ ~330 kPa" in the head phantom. With the current rifle calibration the 7.62×39 gives 197 kPa
  (§14.4), i.e. the rifle anchor no longer holds. The constant itself was not changed.
- `pNear` above 2266 N is an extrapolation (flagged in the output).
- Ricochet criterion (no source; onset 81.5° for 9 mm FMJ at 360 m/s not compared with data).
- Bone yaw kick, bone fragment counts / speeds / mass shares.
- Fragmentation width, mass loss and Cd multiplier; `fragYaw`; M193 v50 from a non-peer-reviewed source.
- JHP: hollow-point Cd and expansion length; JHP depth 28.2 cm (no measurement to compare).
- Rifle Lg: 5.56 from a single series; Peters & Sebourn 1996 (the primary source for yaw and cavity modelling) was
  not available; Lg and pCav should be refitted if it becomes available.
- Organ ε_tol (inelastic and lung), organ masses, spleen IV/V mapping.
- Organ bleeding gain (0.5, open item [K4]); vena cava lumen and flow; femoral lumen; femoral segment choice (common vs
  superficial femoral, common kept); single-segment aorta (flow falls to 2.8 L/min supracoeliac and 0.9 L/min
  infrarenal [KB36]).
- All voxel-anatomy tissue presets (cancellous bone, cartilage, hollow viscus, fluid-filled organ, solid organ, fat,
  airway, generic artery/vein).
- Gelatin ρ = 1040 kg/m³ is described as a literature value without a specific citation.

### 15.3 Structural limitations

- One-dimensional path integration with deflection; no transverse geometry of the projectile beyond A(ψ).
- No deformation (flattening) of lead bullets; no expansion plugging by clothing or barriers.
- No exterior ballistics: velocity, direction and yaw are constant in air gaps; no yaw oscillation in air; no spin
  decay in tissue.
- Brain uses 10 % gelatin parameters, while Watkins and Dittmann used 20 % gelatin; this may underestimate pressures.
- Intracranial pressure is a single number: no spatial distribution, no venting through entry and exit holes, no
  tangential-shot reduction other than via shorter brain path (Karger: tangential ≈ 10 % of transverse, not tested), no
  interaction of fractures from multiple shots (Puppe's rule), no cortical contusion from cavity pressure.
- Cavity confinement in the skull is only geometric.
- Stretch damage uses the gelatin cavity radius in every tissue.
- AAST laceration depth is a lower bound without organ surface geometry.
- Bleeding has no physiology (compensation, vasospasm, clotting, fluids), no tamponade, no intracranial or
  compartmental bleeding, no muscle bleeding, no fracture bleeding. Pressure falls linearly with loss.
- Blood volume is per kg; Nadler or BMI-based variants were not implemented.
- Forensic helpers: distribution shapes are estimates; shotgun tables are valid only for the tabulated gun, choke and
  load; sloped ground and near-obstacle rules for casings are not implemented.

### 15.4 Inconsistencies between source comments, design notes and code

These do not change behaviour; the code values are the ones documented above.

- **Skin density.** `Skin()` uses ρ = 1100 kg/m³ (ESTIMATE), slightly above muscle (1060 kg/m³); σ equals muscle
  (4.4 MPa). An earlier comment described both as "the same as muscle"; no source for skin density is cited yet.
- **Fat strength.** The Maiden 2014 inversion in the design notes gives fat σ = 9.3 MPa (the highest J/m of all tissues),
  but `Fat()` uses σ = 1.5 MPa labelled ESTIMATE. The reason for not using the inverted value is not documented.
- **Aorta strength.** The design notes say Maiden's aorta value is unusable (316 J/m × 25 mm exceeds the BB's total
  energy) and suggest using the fat value; `Aorta()` uses σ = 4.4 MPa (muscle-like).
- Older design-note tables (rifle Lg 4 cm / 10 cm as ESTIMATE; rifle gelatin depths and head-phantom energies before the
  muscle recalibration; bleeding constants before the swine-data update; carotid 7 mm / 400 mL/min; stray-pellet band
  0.75–1.5 diameters) are superseded by the values in the code.
