# Changelog

All notable changes are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added
- Quality gates: `WBSIM_STRICT_WARNINGS`, `WBSIM_WARNINGS_AS_ERRORS` and `WBSIM_SANITIZE` CMake options; CI builds every platform with the strict set as errors, runs ASan+UBSan, clang-tidy, cppcheck and clang-format.
- `determinism` test: the validator's full output must be byte-identical to `tests/validate_output.txt`.
- Header self-containment tests in C++17, C++20 and C++23 modes.
- `docs/DEVELOPMENT.md` and `docs/DEVELOPMENT_PLAN.md`.

### Changed
- `wb::kNoYaw` (a `double` infinity) replaces the C macro `INFINITY` for projectiles that never yaw. Same value, no output change.

## [0.1.0] — unreleased

First public release, extracted from the physics core of the WBSim forensic investigation game.

### Added
- `include/wbsim/BallisticCore.h`: header-only C++17 core — Poncelet-type penetration with yaw, deflection and fragmentation; temporary and permanent cavity; skin and bone plates with ricochet and bevelling; closed-skull pressure and fracture model; devitalized tissue, AAST 2018 organ grades, head trajectory classes; bleeding sources and blood-loss timeline; multi-target carry state; casing ejection, range-of-fire and shotgun pattern helpers.
- Tissue presets with English name strings (`gelatin`, `skull_vault`, `muscle`, `liver`, …).
- Validation suite (`tests/validate.cpp`) and calibrated-value regression guard (`tests/reference.txt`).
- Calibration tools (`tools/calibration/`).
- Examples (gelatin block, head phantom, bleeding timeline) and the `wbsim-shot` command-line tool with JSON output.
- CMake package (`find_package(wbsim_core)` → `wbsim::core`), CI on Linux, macOS and Windows.
- Documentation: physics model, references, roadmap.
