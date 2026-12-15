# wbsim-core

[![ci](https://github.com/Helyosfer/wbsim-core/actions/workflows/ci.yml/badge.svg)](https://github.com/Helyosfer/wbsim-core/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![C++17](https://img.shields.io/badge/C%2B%2B-17-informational)
![header-only](https://img.shields.io/badge/header--only-no%20dependencies-success)

**An engine-independent wound ballistics physics core where every number has a source.**

wbsim-core simulates what happens when a projectile enters tissue: how deep it goes, how it yaws and deflects, the temporary and permanent cavity it creates, how it perforates skin and bone, the pressure it causes inside a closed skull, how much tissue is devitalized, and how fast the resulting injuries bleed. It is a header-only C++17 library with no dependencies beyond the standard library (also available as one generated header), and it ships with a validation suite that compares the model against published measurements.

Each parameter carries one of four labels: **CALIBRATED**, **VALIDATION**, **SOURCE** or **ESTIMATE**. You can always tell a fitted number from a measured one, a sourced one and an assumption.

> **Intended use:** education, research on models, and simulation/visualization. wbsim-core describes mechanisms at the population level. It is **not** a clinical or forensic decision tool and deliberately produces **no individual survival or lethality predictions**. See [Scope and ethics](#scope-and-ethics).

---

## Contents

- [Why](#why)
- [Quick start](#quick-start)
- [What is modelled](#what-is-modelled)
- [How well does it match the data?](#how-well-does-it-match-the-data)
- [Command-line tool](#command-line-tool)
- [Using the library](#using-the-library)
- [Building and testing](#building-and-testing)
- [Repository layout](#repository-layout)
- [Documentation](#documentation)
- [Scope and ethics](#scope-and-ethics)
- [Roadmap](#roadmap)
- [Contributing](#contributing)
- [Citing](#citing)
- [License](#license)

## Why

Films and games almost always get wound ballistics wrong: bullets throw people across rooms, every hit looks the same, and "stopping power" is a magic number. Published wound ballistics, on the other hand, is scattered across decades of gelatin tests, animal studies and clinical series. Very little of it is available as runnable, inspectable code.

wbsim-core puts that literature into a small, testable model:

- **Transparent.** About 3,900 lines of headers in small modules (penetration, damage, bleeding, skull, forensics, I/O). Every constant states its value, unit, label and source in the code itself, and [docs/PARAMETERS.md](docs/PARAMETERS.md) is generated from those comments.
- **Checked against data.** `ctest` runs 90 pass/fail checks ([report](docs/VALIDATION_REPORT.md)): 37 against independent published data, 24 against the data the model was calibrated to, 18 consistency checks and 11 reproduced definitions. They cover gelatin depth and energy loss, skin and skull perforation thresholds, intracranial pressure, devitalized muscle mass, bleeding consistency and more. A regression guard stops calibrated outputs from drifting silently.
- **Honest about what it doesn't know.** Unknowns are labelled ESTIMATE, open conflicts with the literature are documented, and visual conveniences are kept separate from physics. Monte Carlo and sensitivity tools ([docs/UNCERTAINTY.md](docs/UNCERTAINTY.md)) show which constants actually matter.
- **Engineered like infrastructure.** Byte-identical results on Linux, macOS and Windows; strict warnings as errors on GCC, Clang and MSVC; AddressSanitizer and UBSan; clang-tidy and cppcheck; line coverage gated at 90 %; 82 unit and property tests on top of the validation suite.
- **Embeddable.** No engine and no allocator assumptions. You supply a `TissueSampler`: any function from a 3D position to a tissue (slabs, meshes, voxel atlases, signed-distance fields). The same header already runs inside an Unreal Engine 5 game and in the standalone test suite.

## Quick start

```bash
git clone https://github.com/Helyosfer/wbsim-core.git
cd wbsim-core
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/examples/wbsim-shot --projectile 9mm-fmj --tissue gelatin
```

```text
9x19 mm 124 gr full metal jacket, 360 m/s into gelatin (1.00 m block)
  impact velocity      360.0 m/s   energy 521 J
  depth                 51.2 cm
  energy deposited       521 J
  max temp. cavity      10.0 cm at 16.8 cm
  max yaw                180 deg
  permanent cavity      47.0 cm^3
```

## What is modelled

| Area | What the core computes |
|---|---|
| **Penetration** | Poncelet-type force `F = A(ψ)·[½·ρ·Cd(ψ)·v² + σ]`, integrated in 0.25 mm steps. The strength term σ brings the projectile to rest at a finite depth. |
| **Yaw and deflection** | Yaw growth `tan(ψ/2) = tan(ψ₀/2)·e^(x/Lg)`, area and drag as functions of yaw, lift-driven path deflection, density-scaled yaw length. |
| **Expansion and fragmentation** | Hollow-point expansion above a threshold velocity; velocity-dependent (logistic) fragmentation of rifle bullets at high yaw. |
| **Cavities** | Temporary cavity radius from force `r = √(F / (π·p_cav))`, limited by confinement (e.g. inside the skull); permanent cavity (crush) volume. |
| **Skin and bone** | Entry energy-density thresholds, a ricochet criterion, embedding, bone defect geometry with lognormal bevelling, and bone fragment spawns (visual only). |
| **Closed skull** | Pressure at the skull wall and near the path, probabilities of indirect and "explosive" fractures, radial and concentric fracture lines. |
| **Injury** | Devitalized tissue (crush + stretch), capped by organ mass. Organ grades on the AAST 2018 scale (liver, spleen, kidney). Head trajectory classes (Gressot 2014) and the Baylor score. |
| **Bleeding** | Bleeding sources from injured vessels and organs (orifice flow, capped by vessel inflow and cardiac output), a blood-loss timeline with ATLS classes, and tourniquets for limb sources. |
| **Multiple targets** | Exit and re-entry within the same body, and carrying the projectile state from one target to the next. |
| **Forensic helpers** | Cartridge-case ejection zones, range-of-fire classification (soot, stippling), shotgun pattern diameter ↔ distance, body fall trajectory. |
| **Tissue presets** | 10 % gelatin, skin, skull vault, thin bone, brain, muscle, liver, spleen, kidney, heart, lung, great vessels, fat, cartilage, cancellous bone, hollow and fluid-filled organs, and more. |
| **Projectile presets** | Steel sphere, 9 mm FMJ and JHP, .38 LRN, .45 ACP FMJ, .357 SIG FN, 5.56 mm M193, 7.62×39 mm FMJ. |

The full model, with every equation, parameter table and limitation, is in **[docs/MODEL.md](docs/MODEL.md)**.

<p align="center">
  <img src="docs/figures/wound_profile_9mm_fmj.svg" alt="Computed wound profile of a 9 mm FMJ bullet in 10 % gelatin: temporary and permanent cavity along the path" width="760">
</p>

The figure is drawn by the library itself (`wbsim-plot`); more in [docs/FIGURES.md](docs/FIGURES.md).

### Confidence labels

| Label | Meaning |
|---|---|
| **CALIBRATED** | Fitted to a measurement. |
| **VALIDATION** | Not fitted; compared with independent data. |
| **SOURCE** | Taken directly from a primary source (e.g. ATLS 10th edition). |
| **ESTIMATE** | No source yet; a documented assumption with its rationale. |

## How well does it match the data?

The penetration of a steel sphere in 10 % gelatin, calibrated against Jussila 2004:

| Velocity | Model | Measured |
|---|---|---|
| 120 m/s | 48 mm | 49 mm |
| 150 m/s | 67 mm | 67 mm |
| 180 m/s | 86 mm | 85 mm (Fackler 1985: 85 ± 5) |
| 250 m/s | 127 mm | 127 mm |

<p align="center">
  <img src="docs/figures/calibration_steel_sphere.svg" alt="Steel sphere penetration depth against impact velocity: model and Jussila 2004 regression" width="760">
</p>

Some checks that were **not** fitted and still agree: the sphere energy loss measured by Maiden 2014 (98.2 vs 98.8 J/m), Kerkhoff's velocity-independent deflection (6.46° and 6.53° at 300 and 420 m/s, against the 360 m/s value it was fitted to), the path pressure of a 3 mm sphere in Watkins' brain model (55 vs 65 kPa), and the energy a 6 mm sphere deposits in pig muscle (346 vs 400 J, Jussila 2005). Other agreements, such as the 9 mm peak temporary cavity of Keys 2015 (10.0 cm) and the intracranial pressures of Dittmann and Watkins, are calibrations and are labelled as such. Every check, with its target range and citation, is printed by `wbsim_validate`. The bibliography is in [docs/REFERENCES.md](docs/REFERENCES.md).

## Command-line tools

`wbsim-shot` fires one projectile into a homogeneous block. With `--json` it becomes a bridge to Python, R, MATLAB or JavaScript:

```bash
wbsim-shot --projectile 556-m193 --tissue muscle --length 0.3 --json
```

```python
import json, subprocess
out = subprocess.run(["wbsim-shot", "--projectile", "9mm-jhp", "--tissue", "gelatin", "--json"],
                     capture_output=True, text=True, check=True).stdout
print(json.loads(out)["penetration_depth_m"])
```

Run `wbsim-shot --help` for the list of projectiles and tissues.

Layered targets are described in JSON ([docs/SCENARIOS.md](docs/SCENARIOS.md), validated by a [JSON Schema](schema/scenario.schema.json)):

```json
{
  "wbsim_scenario": 1,
  "description": "Re-entry: the projectile perforates an upper arm, crosses 5 cm of air and enters the chest wall. Velocity, yaw and direction carry across the gap.",
  "projectile": { "preset": "9mm-fmj" },
  "target": {
    "layers": [
      { "tissue": "skin",   "thickness": 0.003 },
      { "tissue": "muscle", "thickness": 0.075 },
      { "tissue": "skin",   "thickness": 0.003 },
      { "air": 0.05 },
      { "tissue": "skin",   "thickness": 0.003 },
      { "tissue": "fat",    "thickness": 0.010 },
      { "tissue": "muscle", "thickness": 0.020 },
      { "tissue": "lung",   "thickness": 0.150 }
    ]
  }
}
```

```bash
wbsim-shot --scenario examples/scenarios/arm_then_torso.json          # per-layer energy, exit, deflection
wbsim-mc   --scenario examples/scenarios/head_phantom.json --runs 500  # shot-to-shot scatter (percentiles)
wbsim-mc   --scenario examples/scenarios/gelatin_long_block.json --sensitivity
wbsim-plot --scenario examples/scenarios/head_phantom.json --plot profile --out profile.svg --csv steps.csv
```

`wbsim-mc` draws the entry yaw (1–3°, Fackler 1987) and the other random inputs per shot with a reproducible seed, and reports p05/p50/p95. `--sensitivity` shows how much each output changes when each model constant changes by ±10 %.

## Using the library

From Python (see [docs/BINDINGS.md](docs/BINDINGS.md); `pip install .` from a checkout):

```python
import wbsim
r = wbsim.shoot("9mm-fmj", "gelatin")
print(r["penetration_depth_m"], r["max_temporary_cavity_diameter_m"])
print(wbsim.Scenario.block("556-m193", "muscle", length=0.3).monte_carlo(runs=500, threads=4)["residual_velocity_m_s"])
```

In the browser: `web/` is a static demo page that runs the C interface compiled to WebAssembly (choose a projectile,
velocity and tissue, or a layered example target such as the head phantom; see the energy and temporary-cavity
profile with layer boundaries and the shot-to-shot scatter). Build it with
`web/build.sh` (Emscripten; see [docs/BINDINGS.md](docs/BINDINGS.md#webassembly)); CI builds and tests it on every
pull request.

From C, or any language with a C foreign-function interface: link the `wbsim_c` shared library and include
[`wbsim/c/wbsim_c.h`](include/wbsim/c/wbsim_c.h).

From C++, the core is header-only. Either copy the single-header distribution `single_include/wbsim/wbsim.h` into your project, or use CMake:

```cmake
include(FetchContent)
FetchContent_Declare(wbsim_core GIT_REPOSITORY https://github.com/Helyosfer/wbsim-core.git GIT_TAG main)
FetchContent_MakeAvailable(wbsim_core)
target_link_libraries(my_app PRIVATE wbsim::core)
```

Or install it and use the CMake package or pkg-config:

```bash
cmake -S . -B build && cmake --build build && cmake --install build --prefix /opt/wbsim
```

```cmake
find_package(wbsim_core 0.2 REQUIRED)            # CMAKE_PREFIX_PATH=/opt/wbsim
target_link_libraries(my_app PRIVATE wbsim::core) # and wbsim::c for the C interface library
```

`pkg-config --cflags --libs wbsim_core` works too. Draft recipes for vcpkg and Conan are in
[`packaging/`](packaging/) (see [docs/RELEASING.md](docs/RELEASING.md)). `wb::Version()` and the
`WBSIM_VERSION_*` macros in `wbsim/version.h` give the library version.

A shot into a layered target. The sampler is any callable that returns the tissue at a point:

```cpp
#include "wbsim/BallisticCore.h"
using namespace wb;

const Core core;
const TissueParams skin = Skin(3), skull = SkullVault(1), brain = Brain(4);

// Slabs along +x: 4 mm skin, 6 mm skull, 15 cm brain.
auto head = [&](const Vec3& p) -> Sample {
    if (p.x < 0)      return {};                        // outside: no tissue
    if (p.x < 0.004)  return {&skin,  {-1, 0, 0}};      // tissue + outward normal of the nearest face
    if (p.x < 0.010)  return {&skull, {-1, 0, 0}};
    if (p.x < 0.160)  return {&brain, {-1, 0, 0}};
    return {};
};

Result r = core.Penetrate(Fmj9(360.0), head, /*entry*/ {0, 0, 0}, /*direction*/ {1, 0, 0});
IntracranialResult icp = Intracranial(core.K, r, {brain.id}, Fmj9().m);
// r.depth, r.maxCavD, r.boneEvents, icp.pWall, icp.probIndirect, ...
```

The [`examples/`](examples/) folder has three complete programs:

| Example | Shows |
|---|---|
| [`gelatin_block.cpp`](examples/gelatin_block.cpp) | Summary and a depth profile (velocity, yaw, force, cavity) as CSV |
| [`head_phantom.cpp`](examples/head_phantom.cpp) | Bone perforation, bevelling, closed-skull pressure and fractures |
| [`bleeding_timeline.cpp`](examples/bleeding_timeline.cpp) | Injury assessment, bleeding sources, a blood-loss timeline with and without a tourniquet |

## Building and testing

Requirements: a C++17 compiler (GCC 9+, Clang 10+, MSVC 2019+), CMake 3.16+. Python 3 is optional and only used for the reference, documentation and schema checks.

```bash
cmake -S . -B build -DWBSIM_BUILD_CALIBRATION=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

| Test | What it checks |
|---|---|
| `validate` | All 90 calibration and validation checks pass (`wbsim_validate`) |
| `reference` | Calibrated outputs match [`tests/reference.txt`](tests/reference.txt) within 1 % |
| `determinism` | The validator's full output is byte-identical to a committed golden file, on every platform |
| `unit_*` | 82 unit and property tests: conservation, monotonicity, step-size convergence, input validation, JSON, Monte Carlo |
| `single_header`, `header_*` | The generated single header is up to date; every header compiles on its own in C++17, 20 and 23 |
| `parameters_doc_up_to_date`, `scenario_schema` | Generated docs and example scenarios are in sync with the code and the schema |
| `example_*`, `wbsim_shot_*`, `wbsim_mc_*` | Examples and CLIs build and run; malformed input is rejected |
| `c_api_example`, `python_bindings`, `python_example` | The C interface (compiled as C99) and the Python package |
| `figures_up_to_date`, `wbsim_plot_*` | Documentation figures are regenerated, well-formed and unchanged |
| `install_and_consume`, `version_consistent` | Installing works: a separate project builds against the installed CMake package and pkg-config file; all version numbers agree |
| `validation_report_up_to_date`, `doc_facts_up_to_date` | [docs/VALIDATION_REPORT.md](docs/VALIDATION_REPORT.md) matches the validator's output; counts quoted in this README and the application summary match the repository |

CI runs every push and pull request on Linux (GCC, Clang), macOS (Clang) and Windows (MSVC) with warnings as errors, plus jobs for AddressSanitizer/UBSan, clang-format/clang-tidy/cppcheck and coverage (≥ 90 % of lines). See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Repository layout

```
wbsim-core/
├── include/wbsim/                  The library (header-only, C++17), one header per module
│   └── BallisticCore.h             Umbrella header: includes every module
├── single_include/wbsim/wbsim.h    Same library as one generated file (tools/amalgamate.py)
├── tests/                          Validation suite, unit/property tests, golden files
├── examples/                       Example programs, the wbsim-shot, wbsim-mc and wbsim-plot CLIs, scenarios/
├── src/                            C interface library (wbsim_c)
├── python/                         Python package (ctypes), tests and examples
├── web/                            Browser demo: the C interface compiled to WebAssembly
├── bench/                          wbsim-bench micro-benchmark
├── tools/calibration/              Fitting programs used to derive calibrated constants
├── schema/                         JSON Schema of scenario files
├── tools/                          Amalgamation, doc generators, format and clang-tidy scripts
├── packaging/                      Draft vcpkg port and Conan recipe
└── docs/                           Physics model, references, architecture, roadmap
```

## Documentation

Start here:

- **[Tutorial 1: a bullet in a gelatin block](docs/tutorials/01-gelatin-block.md)**: one shot, the path profile, what the labels mean
- **[Tutorial 2: a layered target with bone](docs/tutorials/02-layered-target-with-bone.md)**: scenario files, bone events, closed skull, Monte Carlo
- **[Tutorial 3: from injury to a bleeding timeline](docs/tutorials/03-bleeding-timeline.md)**: devitalized tissue, bleeding sources, tourniquet
- **[docs/FAQ.md](docs/FAQ.md)**: scope, accuracy, limitations, how to contribute data

Reference:

- **[docs/MODEL.md](docs/MODEL.md)**: the physics model: equations, parameters, calibration, validation, limitations
- **[docs/REFERENCES.md](docs/REFERENCES.md)**: bibliography and the source keys used in code comments
- **[docs/ROADMAP.md](docs/ROADMAP.md)**: what comes next (Python bindings, WebAssembly demo, Unreal Engine plugin)
- **[docs/SCENARIOS.md](docs/SCENARIOS.md)**: JSON scenario files for layered targets (with a JSON Schema)
- **[docs/UNCERTAINTY.md](docs/UNCERTAINTY.md)**: Monte Carlo scatter and sensitivity of outputs to model constants
- **[docs/FIGURES.md](docs/FIGURES.md)**: generated figures and the `wbsim-plot` tool
- **[docs/BINDINGS.md](docs/BINDINGS.md)**: C interface and Python bindings
- **[docs/PERFORMANCE.md](docs/PERFORMANCE.md)**: benchmark, baseline timings, memory
- **[docs/PARAMETERS.md](docs/PARAMETERS.md)**: every parameter with unit, default, confidence label and source (generated from the headers)
- **[docs/VALIDATION_REPORT.md](docs/VALIDATION_REPORT.md)**: every validation check with its target, label and result, and the open issues (generated)
- **[docs/VALIDATION.md](docs/VALIDATION.md)**: verification: invariants, step-size convergence, determinism
- **[docs/API.md](docs/API.md)**: entry points of the API; `doxygen Doxyfile` builds the full reference
- **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)**: modules, include graph, data flow
- **[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)**: building, tests, sanitizers, static analysis
- **[docs/RELEASING.md](docs/RELEASING.md)**: how a release is cut (tag → draft release)
- **[docs/DEVELOPMENT_PLAN.md](docs/DEVELOPMENT_PLAN.md)**: the 12-phase plan towards 1.0
- **[docs/APPLICATION.md](docs/APPLICATION.md)**: project summary for open-source support programs
- **[CHANGELOG.md](CHANGELOG.md)**: release history

## Scope and ethics

- **Educational and research purpose.** The model explains how wounds form. It must not be used for clinical triage, medico-legal conclusions or any decision about a real person.
- **No individual outcomes.** Published group statistics (e.g. mortality by head trajectory class) are reported as what the cited study found, never as a probability for an individual.
- **Not a weapon-optimization tool.** Features aimed at selecting or optimizing weapons or ammunition against people are out of scope and will not be accepted.
- **Respect for sources.** Only numbers are taken from the literature, always with a citation. No papers, figures or copyrighted text are included.

## Roadmap

Done since 0.1.0: modular headers, unit and property tests, input validation, JSON scenarios, Monte Carlo and sensitivity, a benchmark and multithreaded Monte Carlo, a C interface and Python bindings, SVG figures, tutorials, a generated validation report and an API reference. Release engineering (version header, install test, pkg-config, vcpkg and Conan drafts, release workflow) is in place for 0.2.0. Since then: Python wheels for Linux, macOS and Windows and a WebAssembly browser demo. Later: a standalone Unreal Engine 5 simulator plugin. See [docs/DEVELOPMENT_PLAN.md](docs/DEVELOPMENT_PLAN.md) and [docs/ROADMAP.md](docs/ROADMAP.md).

## Contributing

Contributions are welcome, especially new validation checks against data you can cite. Please read [CONTRIBUTING.md](CONTRIBUTING.md) first: every parameter needs a label and a source, and tests are never loosened to make a change pass. This project follows the [Code of Conduct](CODE_OF_CONDUCT.md). Report security issues as described in [SECURITY.md](SECURITY.md).

## Citing

If you use wbsim-core in teaching material or research, please cite it using [CITATION.cff](CITATION.cff) (GitHub's "Cite this repository" button).

## Origin

wbsim-core is the physics core of **WBSim**, a forensic investigation game in development. In the game, every finding the player examines (bullet path, cavity, fracture, bleeding) is computed by this same header. The game, its cases and its assets are separate and not part of this repository.

## License

[MIT](LICENSE) © 2026 Helyosfer
