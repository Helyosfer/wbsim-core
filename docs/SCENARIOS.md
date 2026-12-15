# Scenario files

A scenario is one shot into a stack of layers, written in JSON. It lets you use the model without writing C++:

```sh
wbsim-shot --scenario examples/scenarios/head_phantom.json            # run, print the result as JSON
wbsim-shot --scenario examples/scenarios/head_phantom.json --trace    # include the step-by-step trace
wbsim-shot --scenario examples/scenarios/head_phantom.json --expand   # print the scenario with presets expanded
```

From C++ (`#include <wbsim/io/scenario.h>`):

```cpp
wb::io::Scenario sc;
std::vector<wb::Issue> issues;
if (!wb::io::LoadScenario(text, sc, issues)) { /* every issue names its JSON path */ }
const wb::Result r = wb::io::RunScenario(wb::Core{}, sc);
std::string json = wb::json::Dump(wb::io::ResultToJson(sc, r), 2);
```

The format is described by a JSON Schema, [`schema/scenario.schema.json`](../schema/scenario.schema.json), which
editors such as VS Code use for completion and inline errors. Units are SI throughout.

## Example

```json
{
  "wbsim_scenario": 1,
  "description": "Layered head phantom.",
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

More in [`examples/scenarios/`](../examples/scenarios): a gelatin block, the head phantom above, an arm-then-chest
shot across an air gap, a grazing ricochet off a skull plate, and a projectile and tissue defined from scratch.

## Geometry

Layers follow each other along +x starting at x = 0; the shot starts at the origin. `shot.obliquity_deg` tilts the
shot in the x-y plane (0 = perpendicular to the layers). Each layer's entering face has the outward normal −x,
which the bone model uses for the incidence angle and ricochet test. A layer's id in the result is its index.

## Reference

### Top level

| Key | Required | Meaning |
|---|---|---|
| `wbsim_scenario` | yes | format version, `1` |
| `description` | no | free text |
| `projectile` | yes | see below |
| `target.layers` | yes | non-empty array of layers |
| `shot.obliquity_deg` | no | angle to the layer normal, (−90, 90), default 0 |
| `options` | no | numerical settings, see below |

### `projectile`

Start from a preset and override fields, or give every field.

| Key | Unit | Meaning |
|---|---|---|
| `preset` | — | `9mm-fmj`, `9mm-jhp`, `38-lrn`, `45-fmj`, `357sig-fn`, `556-m193`, `762x39-fmj`, `steel-bb` |
| `diameter`, `mass`, `length` | m, kg, m | |
| `velocity` | m/s | impact velocity |
| `nose` | — | `sphere`, `round`, `flat`, `hollow_point`, `spitzer` |
| `yaw_length` | m | yaw length L_g; `null` = never yaws |
| `entry_yaw_deg` | deg | yaw at entry (published: 1–3°) |
| `expansion` | — | `{ "ratio", "min_velocity" (m/s), "length" (m) }` or `null` |
| `fragmentation` | — | `{ "v50" (m/s), "width" (m/s), "mass_loss", "drag_multiplier" }` or `null` |

### Layers

A tissue layer is `{ "tissue": …, "thickness": m, "confine_radius": m }`; an air gap is `{ "air": m }`.

`tissue` is a preset name (`gelatin`, `skin`, `skull_vault`, `thin_bone`, `cancellous_bone`, `cartilage`, `muscle`,
`fat`, `brain`, `liver`, `spleen`, `kidney`, `heart`, `lung`, `hollow_viscus`, `fluid_filled_organ`, `solid_organ`,
`airway`, `artery`, `vein`, `femoral_artery`, `aorta`, `vena_cava`, `carotid_artery`) or an object that may start
from a preset and override: `name`, `density` (kg/m³), `strength` (Pa), `entry_energy_density` (J/m²), `bone`,
`bevels`, `elastic`, `fail_strain`, `cavity_tolerance_radius` (m), `organ_mass` (kg), `blood_flow` (m³/s),
`lumen_diameter` (m). Their meaning, defaults and sources are in [PARAMETERS.md](PARAMETERS.md).

`confine_radius` limits the temporary cavity, e.g. brain inside a closed skull (distance to the inner wall).

An air layer between tissue layers makes the projectile leave and re-enter (velocity, yaw and direction are kept
in air); `options.max_air_gap` is raised automatically to the widest air layer.

### `options`

| Key | Default | Meaning |
|---|---|---|
| `step` | 2.5e-4 m | integration step |
| `max_length` | 2 m | safety limit on the path |
| `record_every` | 0 | write a trace record every N steps (0 = none; `--trace` sets 4) |
| `yaw_azimuth_deg` | 0 | orientation of the yaw plane |
| `max_air_gap` | 0 | re-entry search distance (m) |
| `seed` | none | integer; enables the seeded random draws (bone yaw kick, bevel ratio) |
| `fragmentation_roll` | −1 | random number in [0, 1) for the fragmentation draw; negative = deterministic |

## Validation and errors

Unknown keys are errors, so a typo never silently falls back to a default. All values go through the checks in
`wbsim/input_check.h`. Every message names the JSON path:

```text
scenario.json: error: projectile.velocty: unknown key (allowed: preset, diameter, mass, length, velocity, …)
scenario.json: error: target.layers[1].tissue.rho: must be finite and > 0 kg/m^3 (density) (got -5)
scenario.json: error: json: line 3, column 14: expected ',' or '}' in object
```

`wbsim-shot` exits with code 2 on any error; warnings (valid but outside the validated range) go to stderr and the
run continues.

## Output

`ResultToJson` (and `wbsim-shot --scenario`) prints the summary fields of `wbsim-shot --json`, plus:

- `layers`: per layer, `path_m`, `energy_j`, `peak_force_n`, `permanent_cavity_m3`
- `bone_events`: kind (`perforation`, `embedded`, `ricochet`), layer, incidence, velocities, defect diameters, bevelling
- `segments`: entry and exit of each continuous piece of the path (more than one after re-entry)
- `trace` (if recorded): arrays `path_m`, `velocity_m_s`, `yaw_deg`, `force_n`, `cavity_radius_m`, `layer`

## The JSON library

`wbsim/io/json.h` is a small RFC 8259 reader and writer with no dependencies. It reports errors with line and
column, rejects duplicate keys and nesting deeper than 256 levels, decodes `\u` escapes including surrogate pairs,
and prints numbers in the shortest form that round-trips. Numbers use the "C" locale, which is the default unless the
program calls `setlocale`.
