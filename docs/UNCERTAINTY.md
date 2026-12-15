# Uncertainty: shot-to-shot scatter and sensitivity

The integrator is deterministic: the same inputs always give the same result. Two kinds of uncertainty matter when
the results are used, and `wbsim/montecarlo.h` addresses each separately.

1. **Shot-to-shot scatter.** Real shots of the same load into the same block differ, mainly because the entry yaw
   differs. `mc::RunMonteCarlo` draws what the model treats as random and reports percentiles.
2. **Model uncertainty.** Every constant is calibrated, estimated or sourced with some error. `mc::Sensitivity`
   shows how strongly each output depends on each constant, which tells you where better data would matter most.

## Monte Carlo

Per shot (defaults of `mc::Spread`, following [MODEL.md](MODEL.md) §5):

| Drawn input | Distribution | Basis |
|---|---|---|
| entry yaw ψ0 | uniform 1–3° | Fackler 1987 (SOURCE, range); the distribution shape is an ESTIMATE |
| yaw-plane azimuth φ | uniform 0–360° | symmetry |
| fragmentation draw | uniform [0, 1) against the logistic probability | model definition (§5.3) |
| bone randomness | bone contact yaw kick, bevel ratio (lognormal), exit bevelling | Quatrehomme & İşcan 1997/1998; kick magnitude ESTIMATE |

Shot *i* uses its own SplitMix64 generator seeded from (seed, *i*), so a summary does not depend on evaluation
order, a run with more shots extends a run with fewer, and any single shot can be reproduced alone. Results are
identical on every platform.

```sh
wbsim-mc --scenario examples/scenarios/gelatin_long_block.json --runs 500 --seed 1   # add --threads 8 to run in parallel
```

9 mm FMJ into 1 m of 10 % gelatin, 500 shots:

| Output | p05 | median | p95 |
|---|---|---|---|
| stopping depth | 50.7 cm | 51.3 cm | 52.2 cm |
| peak temporary cavity diameter | 9.7 cm | 10.0 cm | 10.2 cm |

The median stabilises by about 400 shots (400 vs 1600 shots: < 0.5 %, unit test `montecarlo.median_converges`).
Through the layered head phantom (`head_phantom.json`) the scatter is much larger, because the bone contact and the
short brain path make the yaw state at the exit vary: energy deposited 408–503 J (p05–p95), maximum yaw 60–138°.

## Sensitivity

`mc::Sensitivity` scales one constant at a time by (1 ± step), default ±10 %, and reports the **elasticity**
(y₊ − y₋) / (2 · step · y₀): an elasticity of −0.4 means a 10 % larger constant gives a ~4 % smaller output.

```sh
wbsim-mc --scenario examples/scenarios/gelatin_long_block.json --sensitivity
```

9 mm FMJ, 1 m of gelatin (deterministic run, ψ0 = 2°):

| Constant | Label | depth | energy deposited | max. temporary cavity |
|---|---|---|---|---|
| `sideAreaFactor` | ESTIMATE | −0.615 | 0 | +0.243 |
| `cdSide` | CALIBRATED | −0.420 | 0 | +0.277 |
| `cdBase` | ESTIMATE | −0.254 | 0 | 0 |
| `cdRound` | ESTIMATE | −0.217 | 0 | −0.144 |
| `pCav` | CALIBRATED | 0 | 0 | −0.503 |
| `cdSphere`, `cdFlat`, `cdSpitzer`, `cdHP`, `kLift`, `fragYaw`, `boneYawKickMax` | | 0 | 0 | 0 |

How to read this:

- The energy deposited is all of the impact energy, because the bullet stops; no constant changes it.
- The cavity diameter follows d ∝ pCav^(−1/2) exactly (elasticity −0.50), as the model defines it.
- The stopping depth of a tumbling bullet is governed by its side-on drag, `cdSide × sideAreaFactor`. These two
  were not fitted independently: `cdSide` was calibrated (.38 LRN 52.5 cm and Keys 2015 energy in the first 15 cm)
  with `sideAreaFactor` fixed at 0.9. Changing one alone (as in this table) mis-states the joint uncertainty; a
  refit of `cdSide` would absorb most of a change in `sideAreaFactor`.
- `cdBase` and `cdRound` matter after the bullet has tumbled past 90° and before it starts to yaw. Both are
  ESTIMATES; data from long gelatin blocks with yaw cards would constrain them (see [ROADMAP.md](ROADMAP.md)).
- Constants that the shot never uses (other nose shapes, bone, fragmentation) have exactly zero elasticity, which is
  checked by the unit tests.

Sensitivity is local (around the current values) and one at a time; it does not capture interactions. It is a
guide to which measurements would most improve the model, not a confidence interval.

## API

```cpp
#include <wbsim/montecarlo.h>
wb::mc::Summary s = wb::mc::RunMonteCarlo(core, projectile, sampler, entry, dir, options, /*n=*/500, /*seed=*/1,
                                          wb::mc::Spread{}, /*threads=*/4);  // same result for any thread count
// s.depth.p05 / p50 / p95, s.energyDeposited, s.maxCavD, s.maxYaw, s.theta, s.exitedFraction, s.shots[i]
auto rows = wb::mc::Sensitivity(core, projectile, sampler, entry, dir, options, /*step=*/0.1);
// rows[k].factor, .label, .elasticity[output] for outputs depth, energy_deposited, max_cavity_diameter, residual_velocity
```
