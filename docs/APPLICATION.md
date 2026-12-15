# wbsim-core: project summary for open-source support programs

This document collects the facts about wbsim-core that applications to open-source support programs (for example AI
coding-tool programs for maintainers) usually ask for. Every number here can be checked in the repository; the
commands that produce them are given. Sections marked *maintainer* are to be completed by the maintainer.

## In one sentence

wbsim-core is an open, dependency-free C++17 library that simulates how a projectile wounds tissue, where every
physical constant is labelled as calibrated, validated, sourced or estimated, and checked against published
measurements on every commit.

## Short descriptions (ready to paste)

**~50 words.** wbsim-core is a header-only C++17 wound ballistics physics core: penetration, yaw, temporary and
permanent cavities, bone perforation, closed-skull pressure and bleeding. Every constant carries a confidence label
and, where one exists, its source, and the test suite compares the model with published gelatin, bone and clinical data (37 independent
checks, 24 calibrations). MIT licensed; built for education, research and simulation.

**~150 words.** Wound ballistics knowledge is spread over decades of gelatin tests, animal studies and clinical
series, and almost none of it exists as code that people can run, inspect and challenge. wbsim-core turns that
literature into a small, testable model. It computes penetration depth, yaw and deflection, cavities, skin and bone
perforation, intracranial pressure, devitalized tissue and blood-loss timelines, and runs anywhere a C++17 compiler
does, with no dependencies; it can also be used from C and Python. Each of its constants is labelled CALIBRATED, VALIDATION, SOURCE or ESTIMATE and cites
its source in the code; a validation suite compares the outputs with published measurements (37 independent checks
and 24 calibrations, with the remaining disagreements listed openly), and a
determinism test checks that results are identical on Linux, macOS and Windows. Scenarios are plain JSON; Monte Carlo and
sensitivity tools show how uncertain each result is. The project deliberately makes no individual survival
predictions and is not a weapon-optimization tool.

## The problem

- **Teaching.** Forensic medicine, emergency medicine and forensic science courses explain wound formation with
  static figures. There is no open model that students can run, change and compare with the data.
- **Research reproducibility.** Published penetration and cavity models are usually described in prose, fitted to
  one data set, and never released as code. Comparing them, or checking them against new data, means
  re-implementing them.
- **Simulation and media.** Games, films and training simulators routinely show physically wrong wounds. Developers
  who want to do better have nothing open and sourced to build on.

## What exists today

| | |
|---|---|
| Language and form | C++17, header-only, standard library only; also one generated single header |
| Size | ~3,900 lines of library headers in 23 modules; ~1,600 lines of unit tests |
| Physics | Poncelet-type penetration with yaw growth, lift-driven deflection, hollow-point expansion, logistic fragmentation, temporary and permanent cavities, skin and bone thresholds, ricochet, bone defects and bevelling, closed-skull pressure and fractures, devitalized tissue, AAST organ grades, bleeding sources and ATLS blood-loss classes, re-entry between targets |
| Forensic helpers | Cartridge-case ejection, range-of-fire classes, shotgun pattern size, body fall |
| Data | 24 tissue presets, 8 projectile presets, every constant labelled and cited ([PARAMETERS.md](PARAMETERS.md), generated from the code) |
| Validation | 90 pass/fail checks: 37 against independent published data, 24 against calibration data, 18 consistency checks, 11 reproduced definitions, plus 4 documented open issues where the model disagrees with data ([VALIDATION_REPORT.md](VALIDATION_REPORT.md), generated on every build) |
| Uncertainty | Monte Carlo scatter with reproducible seeds, one-at-a-time sensitivity ([UNCERTAINTY.md](UNCERTAINTY.md)) |
| Interfaces | C++ API with a pluggable `TissueSampler`; stable C interface; Python package (wheels for Linux, macOS, Windows); WebAssembly browser demo; `wbsim-shot` and `wbsim-mc` CLIs with JSON output; JSON scenario files with a JSON Schema |
| Licence | MIT |

Reproduce the numbers:

```sh
cmake -S . -B build && cmake --build build --parallel && ctest --test-dir build   # 53 CTest entries
./build/tests/wbsim_validate | grep -c '^\[PASS\]'                                  # 90
grep -c 'WB_TEST(' tests/unit/*.cpp                                                # 82 unit and property tests
```

### Examples of agreement with data

| Check | Model | Published |
|---|---|---|
| Steel sphere, 180 m/s, 10 % gelatin: depth | 86 mm | 85 mm (Jussila 2004); 85 ± 5 mm (Fackler 1985) |
| Steel sphere energy loss per metre (not fitted) | 98.2 J/m | 98.8 J/m (Maiden 2014) |
| 9 mm FMJ deflection at 300 and 420 m/s (not fitted; fitted at 360 m/s) | 6.46°, 6.53° | velocity-independent (Kerkhoff) |
| 3 mm sphere, 459 m/s, path pressure in a brain model (not fitted) | 55 kPa | 65 kPa (Watkins) |
| 6 mm steel sphere in pig muscle, energy deposited (not fitted) | 346 J | 400 J (Jussila 2005) |
| 9 mm FMJ peak temporary cavity diameter (**calibrated**) | 10.0 cm | 10.0 cm (Keys 2015) |

## Engineering quality

The project is built so that anyone can trust it without trusting its author:

- **CI on every pull request:** Linux (GCC, Clang), macOS (Clang) and Windows (MSVC), all with strict warnings as
  errors; AddressSanitizer and UndefinedBehaviorSanitizer; clang-format, clang-tidy and cppcheck with pinned
  versions; line coverage gated at 90 %.
- **Determinism:** the validator's full output is compared byte for byte with a committed golden file on all
  platforms, so any change to the physics shows up in review.
- **Property tests:** energy conservation, monotonicity in velocity and density, step-size convergence, symmetry,
  and input fuzzing.
- **Input validation without exceptions:** every input structure has a checker that returns field-level issues.
- **Generated documentation that cannot drift:** the parameter reference and single header are regenerated and
  compared in CI.

Bugs found by this process and fixed: an integration loop that overshot its length limit by one step, a ricochet
that could be counted again on the same surface, and a CLI that silently accepted malformed numbers. In each case
the calibrated outputs stayed byte-identical.

## Development history

The core was first written as the physics engine of **WBSim**, a forensic investigation game in development, and
extracted into this standalone repository under the MIT licence. Since the extraction, development has followed a
public 12-phase plan ([DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md)), one reviewed pull request per phase, each merged
only with all CI jobs green:

| Phase | Pull request |
|---|---|
| 1 Quality gates (strict warnings, sanitizers, static analysis, determinism) | #1 |
| 2 Modular headers and single-header distribution | #2 |
| 3 Unit tests and coverage | #3 |
| 4 Physical invariants (property tests) | #4 |
| 5 Input validation and generated parameter reference | #5 |
| 6 JSON scenario files and schema | #6 |
| 7 Monte Carlo and sensitivity | #7 |
| 8 Performance: benchmark, multithreaded Monte Carlo | #9 |
| 9 C interface and Python bindings | #10 |
| 10 Generated SVG figures and CSV export | #11 |
| 11 Tutorials, FAQ, generated validation report, API reference | #12 |
| 12 Release engineering: version header, install test, pkg-config, vcpkg/Conan drafts, release workflow | #13 |

## How AI coding tools are used

Development of the open-source core is done with an AI coding agent working under the maintainer's review: the
agent proposes each phase as a pull request with tests, CI checks it on four platforms, and the maintainer decides
what is merged. The rules that keep this safe are written into the repository:

- every physical constant needs a label and a citation; the agent may not invent sourced data, and values without a
  source stay `ESTIMATE`;
- tests are never loosened to make a change pass; the determinism golden makes any change to the physics visible;
- changes to calibrated outputs need a stated reason in the pull request.

Support from a program would go towards:

1. **Publishing the Python package on PyPI** (the wheels for Linux, macOS and Windows are already built and tested in
   CI), so the model can be used in teaching notebooks without a compiler.
2. **Hosting and extending the browser demo** (WebAssembly, already in `web/` and tested in CI): layered targets
   and comparisons with published data, for classrooms with no installation.
3. **Validation work:** turning more ESTIMATE constants into CALIBRATED or VALIDATION ones as data is found, and an
   automatically generated validation report for each release.
4. **Review of contributions** from domain experts, who are often not C++ programmers.

## Responsible scope

Wound ballistics is a sensitive subject, and the project's limits are part of its design
([README.md](../README.md#scope-and-ethics), [ROADMAP.md](ROADMAP.md)):

- It describes mechanisms at the population level, for education, research on models and simulation. It is not a
  clinical or forensic decision tool.
- It makes **no individual survival or lethality predictions.** Group statistics from studies are reported as what
  the study found.
- Features for selecting or optimizing weapons or ammunition against people are **out of scope** and will not be
  accepted.
- Only numbers are taken from the literature, always cited; no papers, figures or copyrighted text are included.

## Roadmap

Near term: the 0.2.0 release, the Python wheels (built in CI) on PyPI, the browser demo on GitHub Pages,
submitting the vcpkg and Conan recipes, and more validation data. Later: a standalone Unreal Engine 5 simulator
plugin. See [ROADMAP.md](ROADMAP.md).

## Status and links

- Repository: https://github.com/Helyosfer/wbsim-core
- Licence: MIT. Citation: [CITATION.cff](../CITATION.cff)
- Current version: 0.2.0, prepared for release ([release notes](releases/v0.2.0.md), [CHANGELOG.md](../CHANGELOG.md))

## Maintainer (*maintainer*)

- Name / handle: Helyosfer
- Background and role: *to be completed*
- Time committed to the project: *to be completed*
- Contact: *to be completed*
