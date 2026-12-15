# Validation and verification

wbsim-core is checked at two levels:

1. **Validation**: does the model agree with published measurements? `tests/validate.cpp` compares the model
   against data from the literature and prints every check with its target range, label and source. Calibrated
   values are guarded by `tests/reference.txt`. The physics, the data behind each number and the remaining gaps are
   in [MODEL.md](MODEL.md).
2. **Verification**: does the code do what the equations say? The unit tests (`tests/unit/`) and the
   property tests below check this, independent of any dataset.

## Physical invariants (`tests/unit/test_invariants.cpp`)

| Invariant | How it is checked |
|---|---|
| Energy balance | For every projectile preset in gelatin, muscle, liver, lung and fat: E0 = E_end + Σ deposited (rel. 1e-9). With fragmentation, shed mass carries energy away, so E0 > E_end + Σ deposited and the final mass is lower. |
| Step-size convergence | Halving the default step (0.25 mm → 0.125 mm) moves the stopping depth by < 0.5 % for every preset (table below). |
| Monotonicity | For a nose-forward projectile, depth rises with velocity and mass and falls with diameter (lower sectional density). Depth falls with tissue strength σ and density ρ. |
| Rotation and translation invariance | A half-space shot from six directions and an arbitrary origin gives the same depth, yaw, deflection and cavity (rel. 1e-9; deflection 1e-6). |
| Mirror symmetry | Yaw-plane azimuths φ and φ + π deflect the path to opposite sides by the same amount. |
| Reproducibility | The same RNG seed gives identical bone events, depth and deflection; a different seed changes the drawn bevel ratios. |
| Robustness | 400 random projectiles and tissues (2–15 mm, 0.2–30 g, 1.5–1500 m/s, ρ 1–2500 kg/m³, σ 0–100 MPa, any nose, optional expansion and fragmentation) all give finite results within the length limit. |
| Extreme inputs | Speed below the 1 m/s stop speed, a steel-like target, air, 0.3 mm alternating layers and a 2 cm step all end cleanly. |
| Chained targets | Two 15 cm blocks, the second started from the first's end state, give the same final energy as one 30 cm block (rel. 1e-6). |
| Length limit | A run limited to N·dx takes exactly N steps (regression test for the bug below). |

## Step-size convergence

Stopping depth in 10 % gelatin (m) for each step size; the default is 0.25 mm. The method is first order: halving
the step changes the result by roughly half as much each time.

| Preset | dx = 1 mm | 0.5 mm | **0.25 mm** | 0.125 mm | 0.0625 mm | change at default |
|---|---|---|---|---|---|---|
| Steel BB 180 m/s | 0.0860 | 0.0860 | **0.0860** | 0.0860 | 0.0859 | < 0.01 % |
| 9 mm FMJ | 0.5110 | 0.5120 | **0.5125** | 0.5126 | 0.5128 | 0.02 % |
| 9 mm JHP | 0.2820 | 0.2825 | **0.2825** | 0.2826 | 0.2826 | 0.04 % |
| .38 LRN | 0.5270 | 0.5275 | **0.5278** | 0.5279 | 0.5280 | 0.02 % |
| .45 FMJ | 0.4520 | 0.4525 | **0.4525** | 0.4526 | 0.4528 | 0.03 % |
| 5.56 M193 | 0.2880 | 0.2915 | **0.2935** | 0.2944 | 0.2948 | 0.30 % |
| 7.62×39 FMJ | 0.9010 | 0.9030 | **0.9043** | 0.9048 | 0.9051 | 0.06 % |

"Change at default" is |d(0.25 mm) − d(0.125 mm)| / d(0.125 mm). The fragmenting M193 converges slowest because
fragmentation is triggered when yaw passes 60°, and a coarser step detects that crossing later.

## Bugs found by verification

- **Length limit overshoot (fixed).** The integrator accumulates the path `s` in steps of `dx`. When the length
  limit `maxLen` is a whole number of steps, the accumulated `s` can end a rounding error below the limit, and the
  run took one extra step: a 30 cm run took 1201 steps of 0.25 mm instead of 1200. Two chained 15 cm blocks
  therefore differed from one 30 cm block by ~0.2 % of the final energy. The loop now stops within half a step of
  the limit. No output of the validation suite, the examples or the calibration tools changed (all byte-identical);
  only runs that end on the length limit move by at most one step.

## Determinism across platforms

The validator's full output (151 lines, two decimals) is byte-identical on Linux (GCC, Clang), macOS (Clang) and
Windows (MSVC); the `determinism` test fails on any difference. The single-header distribution produces the same
output (`single_header` test).
