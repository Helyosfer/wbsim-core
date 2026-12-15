# C interface and Python bindings

The C++ library is header-only. For everything that is not C++, a small shared library `wbsim_c` exposes a stable
C interface ([`include/wbsim/c/wbsim_c.h`](../include/wbsim/c/wbsim_c.h)), and the Python package `wbsim` wraps it
with `ctypes`: no compiled extension module, no runtime dependencies.

## Python

```sh
pip install .            # from a checkout: builds wbsim_c with CMake and installs the package
```

Prebuilt wheels (no compiler needed) for Linux x86_64/aarch64 (manylinux_2_28), macOS 11+ (universal2) and Windows
AMD64 are built and tested by the `wheels` workflow and attached to each GitHub release; `pip install` the file for
your platform. They are tagged `py3-none-<platform>` because the library is loaded with ctypes, so one wheel works
with every Python 3 version. `wbsim.__version__` gives the library version.

```python
import wbsim

wbsim.projectiles()                      # {'9mm-fmj': '9x19 mm 124 gr full metal jacket, 360 m/s', ...}
wbsim.tissues()                          # ['gelatin', 'skin', 'skull_vault', ...]

r = wbsim.shoot("9mm-fmj", "gelatin")    # 1 m block; velocity= and length= are optional
r["penetration_depth_m"], r["max_temporary_cavity_diameter_m"], r["layers"][0]["energy_j"]

sc = wbsim.Scenario({                    # any scenario document (docs/SCENARIOS.md), as a dict or JSON text
    "wbsim_scenario": 1,
    "projectile": {"preset": "9mm-fmj"},
    "target": {"layers": [{"tissue": "skin", "thickness": 0.003},
                          {"tissue": "muscle", "thickness": 0.30}]},
})
sc.run()                                 # full result (per layer, bone events, segments)
sc.summary()                             # summary values only, without JSON
sc.profile(every=4)                      # dict of columns: path_m, velocity_m_s, yaw_deg, force_n,
                                         #   temporary_cavity_radius_m, crush_area_m2, layer
sc.monte_carlo(runs=500, seed=1, threads=4)   # percentiles; identical for any thread count
sc.to_dict()                             # the scenario with every preset expanded
```

Invalid input raises `wbsim.WbsimError` with the same messages as the command-line tools, e.g.
`error: target.layers[0].tissue: unknown tissue preset 'jelly' (known: gelatin, skin, ...)`.

A `Scenario` is immutable and can be used from several Python threads at once; ctypes releases the GIL during each
call, so threads run in parallel.

Without `pip`, build the library with CMake and point the package at it:

```sh
cmake -S . -B build && cmake --build build --target wbsim_c
WBSIM_LIBRARY=build/src/libwbsim_c.so python -c "import sys; sys.path.insert(0, 'python'); import wbsim; print(wbsim.version())"
```

The example [`python/examples/penetration_vs_velocity.py`](../python/examples/penetration_vs_velocity.py) prints
depth and cavity size against impact velocity; [`python/tests/test_wbsim.py`](../python/tests/test_wbsim.py) runs
without pytest.

## C

```c
#include "wbsim/c/wbsim_c.h"

char err[512];
wbsim_scenario* sc = wbsim_scenario_block("9mm-fmj", 0.0 /* preset velocity */, "gelatin", 1.0, err, sizeof err);
if (!sc) { fprintf(stderr, "%s\n", err); return 1; }
wbsim_result r;
if (wbsim_run(sc, &r) == WBSIM_OK) printf("depth %.3f m\n", r.penetration_depth_m);
wbsim_scenario_free(sc);
```

Link with `wbsim_c` (CMake target `wbsim::c`). The complete example is
[`examples/c_api.c`](../examples/c_api.c); it is compiled as C99 with warnings as errors in CI, which also checks
that the header is valid C.

| Function | Purpose |
|---|---|
| `wbsim_abi_version`, `wbsim_version` | ABI and library version |
| `wbsim_projectile_count/name/description`, `wbsim_tissue_count/name` | preset registry |
| `wbsim_scenario_from_json`, `wbsim_scenario_block`, `wbsim_scenario_free` | create and free a scenario handle |
| `wbsim_scenario_to_json` | the scenario with presets expanded |
| `wbsim_run`, `wbsim_run_json` | one shot: summary struct, or the full result as JSON |
| `wbsim_profile` | path profile (call with capacity 0 to get the count) |
| `wbsim_monte_carlo` | shot-to-shot scatter summary |
| `wbsim_string_free` | free a string returned by the library |

Rules: functions return `WBSIM_OK` (0) or a negative `WBSIM_E_*` code and never throw or abort; error messages go to
a caller-supplied buffer; strings returned by the library are freed with `wbsim_string_free`; scenario handles
are immutable and thread-safe.

## WebAssembly

`web/build.sh` compiles `src/wbsim_c.cpp` with Emscripten into an ES module (`wbsim.mjs` + `wbsim.wasm`, about
190 KB) and copies the demo page next to it:

```sh
docker run --rm -v "$PWD:/src" -w /src -u "$(id -u):$(id -g)" emscripten/emsdk:7.0.5 web/build.sh build-web
python3 -m http.server -d build-web 8000      # then open http://localhost:8000
```

`web/wbsim_api.mjs` wraps the C functions for JavaScript (`loadWbsim()` → `shoot({projectile, velocity, tissue,
length, every, mcRuns, seed})` and `shootScenario(jsonText, {every, mcRuns, seed})`, both returning the result JSON,
the path profile and an optional Monte Carlo summary). It
works in browsers and in Node; `web/test.mjs` checks it against the native results (9 mm FMJ in 1 m of gelatin:
0.5125 m) in CI. The browser has no threads here, so Monte Carlo runs on one thread (same numbers, by design).

The `pages` workflow can publish the demo and the API reference to GitHub Pages. It is off until the maintainer
enables Pages (Source: GitHub Actions) and sets the repository variable `WBSIM_PAGES` to `true`.

## ABI versioning

`WBSIM_C_ABI_VERSION` (currently 1) changes whenever an existing struct layout or function signature changes.
New functions, and new fields at the end of a struct, keep the version. The Python package checks the version when
it loads the library and refuses to run against a different one. On Linux and macOS the library carries the ABI
version as its SONAME (`libwbsim_c.so.1`).
