# Figures

All figures are drawn by the library itself (`wbsim/io/svg.h`, no plotting dependency) and committed as SVG. They
follow the reader's light or dark theme. `ctest` regenerates them and fails if a committed figure is out of date
(`figures_up_to_date`); CI also attaches freshly generated figures to every run.

```sh
wbsim-plot --figures docs/figures                       # regenerate these figures
python3 tests/check_figures.py build/examples/wbsim-plot docs/figures --update   # same, via the checker
```

Every figure shows **model output**. Only the calibration figure also shows published data, and it says that the
model was fitted to it.

## Wound profile: 9 mm FMJ in 10 % gelatin

![Wound profile of a 9 mm FMJ bullet in gelatin](figures/wound_profile_9mm_fmj.svg)

The classic "wound profile" drawing, computed. The shaded area is the peak radius of the temporary cavity at each
depth, r = √(F / (π·p_cav)) (docs/MODEL.md §4), drawn on both sides of the path; the dark core is the permanent
cavity, the radius of the bullet's projected area. The cavity grows as the bullet yaws and is largest near 17 cm,
when the bullet is side-on; the bullet then travels base-first and stops at 51 cm. The peak diameter (10.0 cm) matches
Keys 2015, the measurement p_cav was calibrated to.

## Wound profile: 5.56 mm M193 in 10 % gelatin

![Wound profile of a 5.56 mm M193 bullet in gelatin](figures/wound_profile_556_m193.svg)

A high-velocity rifle bullet. Yaw grows quickly; at large yaw the bullet fragments (logistic fragmentation model,
docs/MODEL.md §5.3) and the temporary cavity peaks there, then shrinks as the remaining mass slows. The fragmentation
parameters are partly ESTIMATE (see docs/PARAMETERS.md).

## Energy deposited along the path: handgun bullets

![Energy deposition of four handgun bullets](figures/energy_deposition_handgun.svg)

dE/dx (J/m, equal to the drag force in N) against depth for four presets. A round-nose full-metal-jacket bullet
deposits most where it is side-on; an expanding hollow point deposits early and stops sooner; a flat-nose bullet
that does not yaw (in this model) loses energy steadily and travels furthest. This is a description of the model's
mechanics, not a ranking of effectiveness, which the project deliberately does not provide.

## Calibration: steel sphere

![Steel sphere depth against velocity](figures/calibration_steel_sphere.svg)

Depth of a 4.5 mm steel sphere against impact velocity. The band is the regression of Jussila 2004
(l = 0.594·v − 21.92 mm, ±5 mm) to which the strength term σ of gelatin was **calibrated**, so the agreement is by
construction; the independent Fackler 1985 point (85 ± 5 mm at 180 m/s) is shown with its range. Independent
(VALIDATION) checks are listed in docs/MODEL.md and run by `wbsim_validate`.

## Your own plots

```sh
wbsim-plot --scenario examples/scenarios/head_phantom.json --plot profile --out profile.svg
wbsim-plot --scenario examples/scenarios/arm_then_torso.json --plot energy --out energy.svg --csv steps.csv
```

`--plot` is one of `profile`, `energy`, `velocity` or `yaw`; `--every N` sets the record spacing (N × 0.25 mm);
`--csv` writes the step records (columns: `path_m, x_m, y_m, z_m, velocity_m_s, yaw_deg, force_n,
temporary_cavity_radius_m, crush_area_m2, layer, tissue`), which is also the table view of every chart.

From C++:

```cpp
#include <wbsim/io/svg.h>
wb::io::svg::Chart c;
c.title = "Velocity"; c.xLabel = "path (cm)"; c.yLabel = "m/s";
wb::io::svg::Series s; s.name = "9 mm FMJ"; s.x = xs; s.y = ys;   // Kind::Line by default
c.series.push_back(s);
std::string svgText = wb::io::svg::Render(c);
```

Series kinds: `Line` (optionally labelled at its end), `Points` (with optional error bars), `Band` (between `lo`
and `hi`) and `Mirror` (between −y and +y, for wound profiles). Colours come from a fixed categorical order with
separate light and dark steps; charts with two or more series get a legend, so identity never depends on colour
alone. Some light-mode colours (orange, aqua, yellow) are below 3:1 contrast on white, which is why lines are also
labelled directly and the CSV table is always available.
