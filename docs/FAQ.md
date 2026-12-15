# Frequently asked questions

## What is wbsim-core for?

Teaching how wounds form, research on wound-ballistics *models* (comparing them, checking them against new data),
and physically grounded simulation in visualizations and games. See [MODEL.md §1](MODEL.md#1-scope-and-intended-use).

## Can I use it to assess a patient, reconstruct a real shooting or support expert testimony?

No. Many parameters are estimates, several validations are qualitative, and known disagreements with data are listed
openly ([MODEL.md §15](MODEL.md#15-known-limitations-and-open-questions)). The license allows any use, but the model
is not built or validated for decisions about real people, and its documentation says so everywhere.

## Does it tell me whether someone would survive a shot?

No, by design. It produces no survival or lethality probability for an individual. Where a published cohort statistic
is attached to a classification (for example mortality by head-trajectory class in Gressot 2014), it is shown as what
that study found, with its source, not as a prediction. See
[MODEL.md, "Lethality output policy"](MODEL.md#lethality-output-policy).

## Can it rank ammunition or tell me which is "most effective"?

No. Comparing how presets deposit energy explains mechanisms (why a yawing bullet's cavity peaks where it is
side-on); it is not an effectiveness ranking. Features for selecting or optimizing weapons or ammunition against
people are out of scope and will not be accepted ([ROADMAP.md](ROADMAP.md#not-planned)).

## How accurate is it?

It depends on what you ask, which is why every number carries a label:

- **CALIBRATED** outputs agree with the data they were fitted to, by construction.
- **VALIDATION** outputs were not fitted and are compared with independent data. These are the evidence that matters.
- **ESTIMATE** values have no source yet.

[VALIDATION_REPORT.md](VALIDATION_REPORT.md) lists every check with its target and label (37 independent
validations, 24 calibrations, 18 consistency checks, 11 reproduced definitions), and the reported open issues.
[MODEL.md §15.1](MODEL.md#151-disagreements-with-data-not-tuned-away) lists seven known disagreements with data that
were deliberately *not* tuned away.

## Why is a "physics engine" this simple: a 1-D path integration?

Because each additional degree of freedom needs data to constrain it. A one-dimensional path with yaw, drag as a
function of yaw and a strength term reproduces the main published gelatin and muscle observations with few constants,
each of which can be traced to a source. Structural limitations (no bullet deformation, no exterior ballistics, a
single intracranial pressure) are listed in [MODEL.md §15.3](MODEL.md#153-structural-limitations).

## Why does the 5.56 mm bullet make a 31 cm cavity?

Because the post-fragmentation drag multiplier is an ESTIMATE that is probably too high; published values are
10–25 cm. It is open issue §15.1.6 in MODEL.md, and a good first contribution if you have data.

## Is it deterministic? Is it the same on every platform?

Yes. A run with the same inputs gives the same result, and CI checks that the validator's full output is identical
on Linux, macOS and Windows with GCC, Clang and MSVC. Random parts (Monte Carlo, bone details) use explicit seeds;
Monte Carlo results do not depend on the number of threads.

## Which language can I use it from?

C++17 (header-only), C (shared library `wbsim_c`), Python (`pip install .`), and any language with a C foreign-function
interface. The command-line tools print JSON. See [BINDINGS.md](BINDINGS.md).

## How fast is it?

About 55 ns per 0.25 mm step: a whole handgun shot into a gelatin block takes about 0.1 ms on one core
([PERFORMANCE.md](PERFORMANCE.md)).

## How do I contribute data?

Open an issue with the measurement, its source (paper, table, page) and its conditions. A new validation check
needs a published value and a target range; a change to a calibrated constant needs a reason and an updated report.
See [CONTRIBUTING.md](../CONTRIBUTING.md). Only numbers are taken from papers; never their figures or text.

## Where does the name come from?

wbsim-core is the physics core of WBSim, a forensic investigation game in development. The game is a separate,
private project; this repository contains only the engine-independent model.
