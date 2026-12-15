# Development guide

Everything CI checks can be run locally. Commands assume Linux or macOS with CMake ≥ 3.16, a C++17 compiler
and Python 3; on Windows use a Developer PowerShell and drop the `CXX=` prefixes.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DWBSIM_BUILD_CALIBRATION=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

CMake options:

| Option | Default | Meaning |
|---|---|---|
| `WBSIM_BUILD_TESTS` | on when top-level | validation suite, determinism guard, header checks |
| `WBSIM_BUILD_EXAMPLES` | on when top-level | examples and the `wbsim-shot` tool |
| `WBSIM_BUILD_CALIBRATION` | off | fitting programs in `tools/calibration` |
| `WBSIM_STRICT_WARNINGS` | off | extended warning set (`-Wshadow -Wconversion -Wdouble-promotion …`) |
| `WBSIM_WARNINGS_AS_ERRORS` | off | `-Werror` / `/WX` |
| `WBSIM_SANITIZE` | empty | e.g. `address,undefined` (GCC/Clang) |

CI builds with `WBSIM_STRICT_WARNINGS=ON` and `WBSIM_WARNINGS_AS_ERRORS=ON` on Linux (GCC, Clang), macOS (Clang)
and Windows (MSVC). `-Wsign-conversion` is not part of the strict set: tissue ids are plain `int`s that index
`std::vector`, and casting every index would hurt readability of the physics code more than it helps.

## What the tests check

| Test | What it guards |
|---|---|
| `validate` | every model check against published data passes (exit code 0) |
| `reference` | every CALIBRATED output stays within 1 % of `tests/reference.txt` |
| `determinism` | the validator's full output is byte-identical to `tests/validate_output.txt` on every platform |
| `headers_cxx17/20/23` | every public header compiles on its own in each supported standard |
| `single_header`, `amalgamation_up_to_date` | `single_include/wbsim/wbsim.h` is current and behaves exactly like the modules |
| `unit_<suite>` | unit tests in `tests/unit/` (vec3, tissue, projectile, penetration, damage, bleeding, rof, shotgun, casing) |
| `example_*`, `wbsim_shot_*` | examples and the CLI run |

If you change the physics on purpose, regenerate the golden output and explain the change in `CHANGELOG.md`:

```sh
python3 tests/check_output.py build/tests/wbsim_validate tests/validate_output.txt --update
```

## Unit tests

`tests/unit/` uses a dependency-free harness (`tests/unit/harness.h`):

```cpp
WB_TEST(penetration, stops_at_finite_depth) {
    const wb::Core core;
    const wb::Result r = core.PenetrateHomogeneous(wb::Fmj9(), wb::Gelatin10());
    WB_CHECK(!r.exited);
    WB_CHECK_REL(r.E0, r.Eend + /* deposited */ r.energyByTissue[0], 1e-9);
}
```

`build/tests/unit/wbsim_unit` runs every suite; `wbsim_unit penetration bleeding` runs only those. Unit tests check
behaviour (conservation, monotonicity, analytic solutions, boundaries); agreement with published measurements stays
in `tests/validate.cpp`.

## Coverage

CI reports line coverage of `include/wbsim/` and fails below 90 %:

```sh
CXX=g++ cmake -S . -B build-cov -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="--coverage -O0" -DCMAKE_EXE_LINKER_FLAGS=--coverage
cmake --build build-cov && ctest --test-dir build-cov
gcovr -r . --filter include/ --txt-summary build-cov
```

Inline functions that no test calls are never emitted and therefore do not appear in the report; the function
count in the summary shows how many are exercised.

## Sanitizers

```sh
CXX=clang++ cmake -S . -B build-san -DCMAKE_BUILD_TYPE=Debug -DWBSIM_SANITIZE=address,undefined
cmake --build build-san --parallel && ctest --test-dir build-san --output-on-failure
```

## Static analysis and formatting

CI pins `clang-format` 21.1.8 and `clang-tidy` 21.1.6 (`pip install clang-format==21.1.8 clang-tidy==21.1.6`).

```sh
tools/format-check.sh          # check; --fix to apply
tools/tidy.sh                  # clang-tidy on every .cpp, config in .clang-tidy
cppcheck --std=c++17 --language=c++ --enable=warning,performance,portability --inline-suppr \
         --error-exitcode=1 --quiet -Iinclude -Iexamples include examples tests tools/calibration
```

`.clang-format` applies to new code. The physics header, the validation suite and the calibration tools predate
it and are deliberately not reformatted: their dense one-line presets keep the tissue tables readable and keep
the diff against the game's copy of the header small.

## Pull requests

One topic per pull request; CI must be green before merge (squash merge). Physics changes follow
[CONTRIBUTING.md](../CONTRIBUTING.md): every new number carries a label and a reference, and tests are never
loosened to make a change pass. The long-term plan is in [DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md).
