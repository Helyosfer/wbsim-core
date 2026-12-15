# Tutorial 1: a bullet in a gelatin block

You will fire a 9 mm bullet into a block of 10 % ordnance gelatin, read the result, look at how it changes along
the path, and see which numbers in it are fitted to data and which are not. About 15 minutes.

Ordnance gelatin is the standard tissue simulant of wound ballistics: it is transparent, reproducible, and has been
calibrated against muscle. Almost every published bullet test uses it, so it is where a model can be checked best.

## 1. Build

```sh
git clone https://github.com/Helyosfer/wbsim-core.git && cd wbsim-core
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
```

## 2. One shot

```sh
build/examples/wbsim-shot --projectile 9mm-fmj --tissue gelatin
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

What the lines mean:

- **depth**: how far the bullet travels before it stops. The block is 1 m long, so it stops inside: all of its
  energy is deposited.
- **max temp. cavity**: the largest diameter of the *temporary* cavity, the short-lived stretch of the gelatin
  around the path, and where along the path it occurs.
- **max yaw**: the angle between the bullet's axis and its path. 180° means it ends up travelling base-first.
- **permanent cavity**: the volume crushed directly by the bullet (its projected area times the path).

Compare an expanding hollow-point bullet:

```sh
build/examples/wbsim-shot --projectile 9mm-jhp --tissue gelatin
```

```text
  depth                 28.2 cm
  max temp. cavity      12.6 cm at 2.0 cm
  max yaw                  2 deg
  expanded to           1.60 x calibre
```

It opens up to 1.6 times its diameter in the first 2 cm, so its larger frontal area slows it sooner: it stops at
28 cm and does not tumble.

## 3. Along the path

The summary hides the interesting part: what happens *on the way*. Draw it:

```sh
build/examples/wbsim-plot --scenario examples/scenarios/gelatin_block.json --plot profile --out profile.svg --csv steps.csv
```

![Wound profile](../figures/wound_profile_9mm_fmj.svg)

The CSV has one row per millimetre (`--every 4` steps of 0.25 mm). A few rows of it, every 4 cm:

| path (cm) | velocity (m/s) | yaw (°) | dE/dx (J/m) |
|---:|---:|---:|---:|
| 1 | 355 | 2 | 1322 |
| 5 | 336 | 6 | 1334 |
| 9 | 315 | 13 | 1493 |
| 13 | 287 | 30 | 1996 |
| 17 | 242 | 64 | 2598 |
| 21 | 191 | 111 | 1857 |
| 25 | 151 | 147 | 965 |
| 33 | 106 | 174 | 377 |
| 49 | 31 | 180 | 184 |

The story the model tells, which is also what high-speed video of gelatin tests shows: the bullet enters almost
nose-first (2°), its yaw grows slowly and then quickly, and it is side-on around 17–20 cm. There its drag, the energy
it deposits per centimetre and the temporary cavity are largest. It then turns base-first and coasts to a stop.

The yaw follows tan(ψ/2) = tan(ψ₀/2)·e^(x/L), where L is the bullet's "yaw length"
([MODEL.md](../MODEL.md)). The force is F = A(ψ)·[½·ρ·C_d(ψ)·v² + σ]: an inertial drag term and a strength term σ
that brings the bullet to rest at a finite depth.

## 4. From Python

```sh
pip install .        # builds the C library and installs the "wbsim" package
```

```python
import wbsim

for v in (300, 360, 420):
    r = wbsim.shoot("9mm-fmj", "gelatin", velocity=v)
    print(v, round(100 * r["penetration_depth_m"], 1))    # 41.6, 51.2, 59.8 cm
```

`wbsim.profile("9mm-fmj", "gelatin", every=4)` returns the same columns as the CSV, as lists, ready for matplotlib
or pandas.

## 5. How much should you trust these numbers?

Open [VALIDATION_REPORT.md](../VALIDATION_REPORT.md) and find the 9 mm rows:

- `9 mm FMJ first 15 cm energy (Keys 2015)` and `9 mm FMJ peak cavity diameter (Keys 2015)` are **CALIBRATED**: the
  drag coefficient of a side-on bullet and the cavity constant `pCav` were *fitted* to these measurements, so
  agreement says nothing new.
- `9 mm FMJ deflection 300 m/s (Kerkhoff, v-indep)` is **VALIDATION**: the deflection model was fitted at 360 m/s
  only, and the measured fact that deflection does not depend on velocity is reproduced at 300 and 420 m/s without
  further fitting.

Every constant in the code carries one of these labels (or SOURCE / ESTIMATE); see
[PARAMETERS.md](../PARAMETERS.md). [UNCERTAINTY.md](../UNCERTAINTY.md) shows which constants the depth is most
sensitive to.

## 6. Try it yourself

- Shoot the steel sphere (`--projectile steel-bb`) at 120, 180 and 250 m/s (`--velocity`) and compare with the
  calibration figure in [FIGURES.md](../FIGURES.md).
- Make the block shorter than the depth (`--length 0.3`): the bullet now exits, and `energy deposited` is less
  than the impact energy.
- Change the tissue to `muscle` or `lung` and explain the difference in depth from the density ρ and strength σ in
  [PARAMETERS.md](../PARAMETERS.md).

Next: [Tutorial 2: a layered target with bone](02-layered-target-with-bone.md).
