# Tutorial 2: a layered target with bone

You will describe a target made of layers in a JSON file, shoot through a skull phantom, read the bone events, and
use Monte Carlo to see how much the result scatters from shot to shot. About 20 minutes. It assumes the build from
[Tutorial 1](01-gelatin-block.md).

## 1. A scenario file

[`examples/scenarios/head_phantom.json`](../../examples/scenarios/head_phantom.json):

```json
{
  "wbsim_scenario": 1,
  "projectile": { "preset": "9mm-fmj" },
  "target": {
    "layers": [
      { "tissue": "skin",        "thickness": 0.004 },
      { "tissue": "skull_vault", "thickness": 0.006 },
      { "tissue": "brain",       "thickness": 0.140, "confine_radius": 0.07 },
      { "tissue": "skull_vault", "thickness": 0.006 },
      { "tissue": "skin",        "thickness": 0.004 }
    ]
  },
  "options": { "seed": 42 }
}
```

Layers follow each other along the shot. `confine_radius` limits the temporary cavity inside the closed skull.
`seed` makes the random parts (bevelling of bone holes, a small yaw kick at bone contact) reproducible. Every key is
described in [SCENARIOS.md](../SCENARIOS.md), and a typo is rejected with its path:

```sh
build/examples/wbsim-shot --scenario examples/scenarios/head_phantom.json
```

## 2. Reading the result

The JSON output has a summary, one entry per layer, and the bone events. From Python:

```python
import wbsim
r = wbsim.run_scenario(open("examples/scenarios/head_phantom.json").read())

for layer in r["layers"]:
    print(layer["tissue"], round(layer["energy_j"], 1))
# skin 19.2, skull_vault 59.5, brain 297.8, skull_vault 90.1, skin 30.4

for b in r["bone_events"]:
    print(b["kind"], round(b["velocity_before_m_s"]), round(b["velocity_after_m_s"]),
          round(1000 * b["arrival_defect_diameter_m"], 1), round(1000 * b["departure_defect_diameter_m"], 1),
          b["beveled"])
# perforation 353 332  9.3 13.1 True
# perforation 189 116 13.4 13.4 False
```

- At the **entry** the bullet perforates the 6 mm plate. The hole is larger on the inside (13.1 mm) than on the
  outside (9.3 mm): **internal bevelling**, the classic sign of an entry wound in a skull. The bevel ratio is drawn
  from a lognormal distribution fitted to Quatrehomme & İşcan.
- Inside the brain the bullet yaws, so it reaches the far wall at 189 m/s with a larger presented area; whether an
  exit hole is bevelled is drawn with a probability (here: not bevelled).
- The bullet leaves with 77 m/s.

The thresholds for skin and bone perforation are calibrated to DiMaio's data; one of them (a 10 mm vault) does not
match yet, and the report says so ([VALIDATION_REPORT.md](../VALIDATION_REPORT.md), "open issues").

## 3. The closed skull

A cavity that opens inside a rigid box raises the pressure. The C++ example
[`head_phantom.cpp`](../../examples/head_phantom.cpp) computes it with `wb::Intracranial`:

```sh
build/examples/example_head_phantom
```

```text
  energy deposited in brain   213 J
  pressure at skull wall      128 kPa
  pressure near the path      2001 kPa
  P(indirect fracture)        0.58
  P(explosive fracture)       0.03
```

The pressures are calibrated to Watkins and Dittmann; the fracture probabilities are logistic functions whose
thresholds are ESTIMATES placed between published handgun and rifle observations ([MODEL.md](../MODEL.md)). They are
probabilities for a physical phantom, not statements about people.

## 4. Shot-to-shot scatter

Real shots differ because the bullet never enters perfectly straight. `wbsim-mc` repeats the shot with the entry
yaw drawn from 1–3° (Fackler 1987), a random yaw plane and random bone details:

```sh
build/examples/wbsim-mc --scenario examples/scenarios/head_phantom.json --runs 500 --threads 4
```

or in Python, `wbsim.Scenario(...).monte_carlo(runs=500, seed=1, threads=4)`:

| | p05 | median | p95 |
|---|---:|---:|---:|
| exit velocity (m/s) | 66 | 101 | 167 |
| maximum yaw (°) | 60 | 110 | 138 |

The scatter is large: whether the bullet is still nose-forward or already sideways when it reaches the far wall
decides how much energy it leaves behind. A single deterministic run (Section 2, 77 m/s) is one sample of this
distribution. The result is identical for any number of threads, and any single shot can be reproduced from its
seed and index ([UNCERTAINTY.md](../UNCERTAINTY.md)).

## 5. Try it yourself

- Add `"shot": { "obliquity_deg": 50 }` to the scenario: the shot meets the plates at an angle. Step the angle and
  watch the bone events: at 30° both plates are perforated, at 50° the bullet stays in the far plate, at 60° it
  ricochets off the inside of the far plate, and near 85° it ricochets off the entry plate. The ricochet criterion is
  an ESTIMATE ([MODEL.md](../MODEL.md)); compare it with published ricochet angles if you have them.
- Remove `confine_radius` and compare the maximum temporary cavity.
- Build your own target from [`arm_then_torso.json`](../../examples/scenarios/arm_then_torso.json): a bullet that
  passes through an arm, crosses air and enters the chest.

Next: [Tutorial 3: from injury to a bleeding timeline](03-bleeding-timeline.md).
