# wbsim-core API reference {#mainpage}

This is the generated reference of the C++ headers (`include/wbsim/`) and the C interface
(`include/wbsim/c/wbsim_c.h`). The physics, every equation and every parameter's source are described in
`docs/MODEL.md`; the documentation index is in the project README.

Where to start:

- `wb::Core::Penetrate` integrates one shot through any `wb::TissueSampler`; it returns a `wb::Result`.
- `wb::ProjectileParams` and `wb::TissueParams` describe the inputs; presets such as `wb::Fmj9()` and
  `wb::Gelatin10()` are in `presets.h` and `tissue.h`.
- `wb::AssessDamage`, `wb::FindBleedingSources`, `wb::SimulateBleeding` and `wb::Intracranial` derive injury,
  bleeding and closed-skull quantities from a `wb::Result`.
- `wb::CheckProjectile`, `wb::CheckTissue`, `wb::CheckOptions` and `wb::PenetrateChecked` validate inputs.
- `wb::io::LoadScenario` and `wb::io::RunScenario` read and run JSON scenario files.
- `wb::mc::RunMonteCarlo` and `wb::mc::Sensitivity` quantify shot-to-shot scatter and parameter sensitivity.
- `wb::io::svg::Render` and `wb::io::StepsToCsv` produce figures and tables.
- `wbsim_c.h` is the stable C interface used by the Python package.

Scope: education, research on models and simulation. The library produces no individual survival or lethality
predictions.
