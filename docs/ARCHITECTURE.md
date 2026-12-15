# Architecture

wbsim-core is header-only C++17 with no dependencies beyond the standard library. The code lives in
`include/wbsim/`, one header per module, all in namespace `wb`. `BallisticCore.h` is the umbrella header that
includes every module; `single_include/wbsim/wbsim.h` is the same code generated as one file by
`tools/amalgamate.py` (CI checks that it is up to date and that it produces byte-identical validator output).

## Modules

| Header | Contents | Depends on |
|---|---|---|
| `vec3.h` | `kPi`, `kNoYaw`, `Deg`/`Rad`, `Vec3` | — |
| `tissue.h` | `TissueParams`, `ETear`, anatomical tags (`ETag`), tissue presets (`Gelatin10`, `Skin`, `SkullVault`, `Muscle`, `Liver`, …) | `vec3.h` |
| `projectile.h` | `ProjectileParams`, `ENose`, `Expansion`, `Fragmentation` | `vec3.h` |
| `constants.h` | `Constants`: every calibration constant of penetration, bone, skull and damage | `vec3.h` |
| `penetration.h` | `Core::Penetrate` (the integrator), `Options`, `Sample`/`TissueSampler`, `Result`, `StepRecord`, `BoneEvent`, `Segment`, `CarryState` | `constants.h`, `projectile.h`, `tissue.h` |
| `damage.h` | `AssessDamage`: devitalized mass, organ fraction, AAST grade | `penetration.h` |
| `head.h` | `ClassifyHead`: trajectory classes and published outcome rates | `penetration.h` |
| `bleeding.h` | `FindBleedingSources`, `SimulateBleeding`, `TbiDominant` | `damage.h`, `head.h` |
| `intracranial.h` | `Intracranial`: closed-skull pressure, indirect/explosive fracture probability, radial and concentric fractures | `penetration.h` |
| `input_check.h` | `CheckProjectile`, `CheckTissue`, `CheckOptions`, `CheckConstants` (errors and warnings, no exceptions), `PenetrateChecked` | `penetration.h` |
| `presets.h` | projectile presets (`SteelBB`, `Fmj9`, `Jhp9`, `Lrn38`, `M193`, …), `Grain`, `Inch` | `projectile.h` |
| `montecarlo.h` | `mc::RunMonteCarlo` (shot-to-shot scatter, percentiles), `mc::Sensitivity` (elasticities of outputs to constants) | `penetration.h` |
| `io/json.h` | minimal JSON reader/writer (`json::Parse`, `json::Dump`, `json::Value`) | — |
| `io/scenario.h` | scenario files: `LoadScenario`, `RunScenario`, `ScenarioToJson`, `ResultToJson`, preset registry | `io/json.h`, `input_check.h`, `presets.h` |
| `forensics/casing.h` | cartridge-case ejection (`casing::Eject`, zones, deterministic `casing::Rng`) | `vec3.h` |
| `forensics/range_of_fire.h` | range-of-fire class and findings (`rof::Classify`, `rof::Evaluate`) | `montecarlo.h` | `mc::RunMonteCarlo` (shot-to-shot scatter, percentiles), `mc::Sensitivity` (elasticities of outputs to constants) | `penetration.h` |
| `io/json.h` | minimal JSON reader/writer (`json::Parse`, `json::Dump`, `json::Value`) | — |
| `io/scenario.h` | scenario files: `LoadScenario`, `RunScenario`, `ScenarioToJson`, `ResultToJson`, preset registry | `io/json.h`, `input_check.h`, `presets.h` |
| `forensics/casing.h` |
| `forensics/shotgun.h` | pellet-pattern diameter tables, distance estimate, placement (`shotgun::…`) | `montecarlo.h` | `mc::RunMonteCarlo` (shot-to-shot scatter, percentiles), `mc::Sensitivity` (elasticities of outputs to constants) | `penetration.h` |
| `io/json.h` | minimal JSON reader/writer (`json::Parse`, `json::Dump`, `json::Value`) | — |
| `io/scenario.h` | scenario files: `LoadScenario`, `RunScenario`, `ScenarioToJson`, `ResultToJson`, preset registry | `io/json.h`, `input_check.h`, `presets.h` |
| `forensics/casing.h` |
| `forensics/fall.h` | body fall trajectory (Cross 2006) | — |

The `io/` headers are not part of the umbrella header or the single-header distribution: include them explicitly.

Include only what you need (`#include <wbsim/penetration.h>` for the integrator alone), or the umbrella header.
Every header compiles on its own in C++17, C++20 and C++23 (`headers_cxx*` tests).

## Include graph

```mermaid
graph TD
  vec3[vec3.h]
  tissue[tissue.h] --> vec3
  projectile[projectile.h] --> vec3
  constants[constants.h] --> vec3
  penetration[penetration.h] --> constants & projectile & tissue
  damage[damage.h] --> penetration
  head[head.h] --> penetration
  bleeding[bleeding.h] --> damage & head
  intracranial[intracranial.h] --> penetration
  presets[presets.h] --> projectile
  casing[forensics/casing.h] --> vec3
  rof[forensics/range_of_fire.h] --> casing
  shotgun[forensics/shotgun.h] --> casing
  fall[forensics/fall.h]
```

## Data flow of one shot

```mermaid
graph LR
  P[ProjectileParams] --> C[Core::Penetrate]
  S[TissueSampler<br/>position → tissue, normal, confinement] --> C
  O[Options<br/>step, records, RNG, carry] --> C
  C --> R[Result<br/>depth, energy, cavity, per-tissue sums,<br/>bone events, segments, end state]
  R --> D[AssessDamage]
  R --> H[ClassifyHead]
  R --> I[Intracranial]
  D --> B[FindBleedingSources → SimulateBleeding]
  R -->|endState| C2[next target: Options::carry]
```

The host application owns geometry: the integrator only asks the sampler "which tissue is at this point, and what
is the outward normal of its nearest surface". A voxel atlas, a mesh, or analytic slabs (see `examples/`) all work.

## Design rules

- **SI units everywhere** (m, kg, s, J, Pa). Helpers `Grain`, `Inch`, `Deg`, `Rad` convert at the edges.
- **Every number is labelled** CALIBRATED / VALIDATION / SOURCE / ESTIMATE in a comment next to it, with the source
  key from `docs/REFERENCES.md`.
- **Deterministic.** Randomness only enters through `Options::rng` / `Options::fragRoll` or a seeded `casing::Rng`.
  Without them the result is a pure function of the inputs, and the validator output is byte-identical across
  GCC, Clang and MSVC on Linux, macOS and Windows (`determinism` test).
- **No allocation inside the step loop** other than the optional `StepRecord` trace.
- **Engine-independent.** No engine types, no I/O in the library headers.
