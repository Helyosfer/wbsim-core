# wbsim-core development plan (v0.1 → v1.0)

Twelve phases, ten steps each. Every phase lands as one pull request (one commit per step where practical),
is merged only when CI is green, and leaves `main` releasable. Physics changes keep the existing labelling rule:
every number is **CALIBRATED** (fitted to data), **VALIDATED** (compared against independent data, not fitted)
or **ESTIMATE** (no source). No new number enters the model without one of these labels and a reference.

Status legend: ☐ planned · ◐ in progress · ☑ done (with PR number)

## Phase 1: Quality gates ☑ (#1)
1. Strict warnings (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion` / `/W4`) as a CMake option, CI builds with `-Werror`
2. AddressSanitizer + UndefinedBehaviorSanitizer CI job
3. `.clang-format` matching the existing style; format-check CI job (no mass reformat of physics code)
4. `.clang-tidy` with a curated check list; CI job on headers
5. cppcheck job
6. Compile the header standalone in C++17, C++20 and C++23 modes
7. `-ffast-math`-free determinism check: same reference output on gcc and clang
8. Header self-containment test (each public header compiles alone)
9. CI concurrency + caching; workflow badge set in README
10. `docs/DEVELOPMENT.md`: how to build, test, sanitize, format

## Phase 2: Modular headers ☑ (#2)
1. `wbsim/vec3.h` (Vec3, constants, angle helpers; not `math.h`, which would shadow the C header)
2. `wbsim/tissue.h` (TissueParams, tissue presets, tags)
3. `wbsim/projectile.h` + `wbsim/presets.h` (ProjectileParams, expansion, fragmentation; presets)
4. `wbsim/constants.h` + `wbsim/penetration.h` (Constants; Core, StepRecord, Result, Options)
5. `wbsim/damage.h` (AssessDamage, OrganDamage)
6. `wbsim/head.h` (ClassifyHead) and `wbsim/intracranial.h` (Intracranial)
7. `wbsim/bleeding.h`
8. `wbsim/forensics/casing.h`, `range_of_fire.h`, `shotgun.h`, `fall.h`
9. `BallisticCore.h` stays as umbrella header; byte-identical validator output (determinism test)
10. Single-header amalgamation (moved forward from Phase 12) and `docs/ARCHITECTURE.md`

## Phase 3: Unit tests ☑ (#3)
1. Tiny dependency-free test harness (`tests/harness.h`), CTest integration
2. Vec3 and unit-conversion tests
3. Tissue preset sanity tests (densities, strengths, tag consistency)
4. Projectile preset tests (mass/diameter/sectional density)
5. Penetration: stopping in finite depth, monotonic depth vs. velocity
6. Yaw: analytic tan(ψ/2) law vs. integrator
7. Damage/bleeding unit tests
8. Range-of-fire classification boundary tests
9. Shotgun table interpolation and inverse tests
10. Coverage job (gcovr summary in the CI job summary; fails below 90 % lines)

## Phase 4: Physical invariants (property tests) ☑ (#4)
1. Energy conservation: E0 = E_end + Σ deposited (all presets)
2. Chained targets equal single target (already in validate; generalize)
3. Step-size convergence: depth changes < 0.5 % when dx halves
4. Monotonicity in velocity, mass, sectional density
5. Symmetry: mirrored geometry → mirrored path
6. Seeded RNG reproducibility across runs
7. No NaN/Inf over a randomized input sweep
8. Extreme inputs (v→0, very thin layers, very dense tissue) terminate
9. Invariant report table in `docs/VALIDATION.md`
10. CI job runs invariants in Release and Debug

## Phase 5: Input validation and errors ☑ (#5)
1. `Validate(const TissueParams&)` returning a list of issues
2. `Validate(const ProjectileParams&)`
3. Options/Constants validation
4. Non-throwing API (`std::optional`/status struct); exceptions never required
5. Clear messages with units
6. Tests for every validation rule
7. CLI rejects invalid input with exit code 2
8. Document every parameter (unit, range, label, source) in `docs/PARAMETERS.md`
9. Generated parameter table checked against header in CI
10. Fuzz-style random input test that only valid outputs or clean errors occur

## Phase 6: Scenario files ☑ (#6)
1. Minimal header-only JSON reader/writer (`wbsim/io/json.h`), no dependencies
2. Scenario schema: projectile + layered target + options
3. Loader with validation errors that point to the field
4. Writer for `Result` (trajectory, energy curve, events)
5. `wbsim-shot` reads scenario files
6. Example scenarios in `examples/scenarios/`
7. Round-trip tests (write → read → identical)
8. JSON Schema file `schema/scenario.schema.json`
9. Malformed input tests
10. Docs: `docs/SCENARIOS.md`

## Phase 7: Monte Carlo and uncertainty ☑ (#7)
1. Seeded ψ0 sampling helper
2. `RunMonteCarlo(scenario, n, seed)` → percentile summary
3. Parameter perturbation (uniform ± step for every constant; per-parameter bounds deferred)
4. One-at-a-time sensitivity analysis tool
5. Convergence check of percentiles vs. n
6. Thread-free determinism (same seed → same output)
7. CLI `wbsim-mc`
8. Example: 9 mm FMJ penetration distribution
9. Tests
10. Docs: `docs/UNCERTAINTY.md`

## Phase 8: Performance ☑ (#9)
1. Micro-benchmark executable (no deps) with stable timer
2. Baseline numbers recorded in `docs/PERFORMANCE.md`
3. Hot-path review (allocation in step loop, reserve)
4. ~~Optional adaptive step size~~ (measured and deferred, see `docs/PERFORMANCE.md`)
5. Benchmark CI job (report only, not gating)
6. Batch API for many shots (`mc::RunMonteCarlo` threads, `mc::SimulateShot`)
7. ~~Compare fixed vs adaptive accuracy~~ (deferred with step 4; step-size convergence is in `docs/VALIDATION.md`)
8. Memory footprint of Result (optional trajectory decimation)
9. Tests for decimation
10. Docs update

## Phase 9: C API and Python ☑ (#10)
1. `wbsim_c.h` stable C ABI (opaque handles)
2. Shared library target `wbsim_c`
3. C example
4. Python ctypes wrapper `python/wbsim/` (no compiled extension needed)
5. Python tests (pytest-free plain asserts runnable in CI)
6. Python example: penetration vs velocity table
7. Packaging (`pyproject.toml`, builds the shared lib via CMake)
8. CI job for C API + Python
9. ABI versioning macro
10. Docs: `docs/BINDINGS.md`

## Phase 10: Visual outputs ☑ (#11)
1. CSV export of step records
2. Dependency-free SVG plot writer (energy deposition vs depth)
3. SVG wound-track profile (temporary/permanent cavity radius vs depth)
4. Comparison plot: model vs reference data points
5. `wbsim-plot` CLI
6. Generated figures in docs (committed, reproducible by script)
7. Validation figure set for README
8. Tests: SVG well-formed, CSV columns
9. CI artifact upload of figures
10. Docs: figures explained

## Phase 11: Documentation ☑ (#12)
1. README rewrite for the public launch ☑
2. `docs/MODEL.md` complete review (partial: corrected calibrated-vs-validated claims in README and summaries; MODEL.md itself already lists limitations in §15)
3. Validation report generated from the validator run (`docs/VALIDATION_REPORT.md`)
4. Tutorial 1: a gelatin block
5. Tutorial 2: layered target with bone
6. Tutorial 3: bleeding timeline
7. Doxygen config + CI doc build (warnings as errors)
8. API comments for every public symbol (partial: main entry points documented in `docs/API.md`; Doxygen lists the rest)
9. FAQ and limitations ("not for clinical or legal use")
10. `docs/APPLICATION.md`: dossier for open-source programs ☑

## Phase 12: Release engineering ☑
1. CMake package config (`find_package(wbsim)`), install test in CI
2. pkg-config file
3. Version header and `WBSIM_VERSION` macros
4. vcpkg port draft (untested until a tag exists)
5. Conan recipe draft (tested with `conan create`)
6. CHANGELOG for 0.2.0
7. Release workflow (tag → GitHub release with source archive)
8. ~~Single-header amalgamation~~ (done in Phase 2); release archive contains `single_include/`
9. Security and support policy review
10. v0.2.0 release notes draft (`docs/releases/v0.2.0.md`; the maintainer tags and publishes)

## Phase 13: Distribution (after 0.2.0 preparation)
1. Counts quoted in README and APPLICATION.md checked by a test (`doc_facts_up_to_date`) ☑ (#14)
2. Python wheels with cibuildwheel: manylinux x86_64/aarch64, macOS universal2, Windows AMD64 and x86, sdist ☑
3. Wheels tested in their build containers and attached to the draft release ☑
4. `wbsim.__version__` ☑
5. WebAssembly build of the C interface (Emscripten) ☑
6. Browser demo page: one projectile, one tissue, depth/energy/cavity plot, no server ☑
7. CI job building the WebAssembly demo ☑
8. Publishing the demo (`pages` workflow ready; the maintainer enables Pages and sets `WBSIM_PAGES`)
9. PyPI upload (maintainer, after the 0.2.0 tag)
10. Docs: distribution channels in README ☑

