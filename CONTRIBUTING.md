# Contributing to wbsim-core

Thanks for your interest. wbsim-core is a small, physics-first library, and the bar for changing a number is higher than the bar for changing code.

## Ground rules

1. **Every number has a label and a source.** A parameter is `CALIBRATED` (fitted to a measurement), `VALIDATION` (compared, not fitted), `SOURCE` (taken from a primary source) or `ESTIMATE` (documented assumption). A pull request that adds or changes a parameter must say which, and cite the source (author, year, table/page). See [docs/MODEL.md](docs/MODEL.md).
2. **Tests are never loosened to make a change pass.** If a validation target is wrong, show why with data.
3. **Calibrated values are guarded.** `tests/reference.txt` holds every calibrated output. If your change moves one by more than 1 %, update the reference in the same PR and explain the change in `CHANGELOG.md`.
4. **No copyrighted text.** Quote numbers, not paragraphs. Do not commit papers or PDFs.
5. **Educational scope.** The library models mechanisms; it does not produce individual survival predictions and is not meant for clinical or forensic decision-making. Contributions that move it in that direction will not be merged.

## Development

```bash
cmake -S . -B build -DWBSIM_BUILD_CALIBRATION=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

- C++17, standard library only, header-only. Keep `include/wbsim/BallisticCore.h` free of dependencies.
- Code must build warning-free with the strict warning set (`-DWBSIM_STRICT_WARNINGS=ON`, see [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)); CI checks Linux, macOS and Windows with warnings as errors, plus sanitizers, clang-tidy, cppcheck and clang-format.
- Units are SI throughout (m, kg, s, J, Pa).

## Good first contributions

- A new validation check against published data you can cite (see "Open questions" in [docs/MODEL.md](docs/MODEL.md)).
- A WebAssembly build for a browser demo — see [docs/ROADMAP.md](docs/ROADMAP.md).
- Tutorials or notebooks for teaching that use the Python package ([docs/BINDINGS.md](docs/BINDINGS.md)).
- Examples for real use cases (teaching material, gelatin test planning).

## Reporting issues

Use the issue templates. For a model question, include the projectile, tissue and velocity, what the model gives, and what the literature says (with a citation).
