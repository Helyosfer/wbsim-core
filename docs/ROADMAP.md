# Roadmap

wbsim-core started as the physics core of WBSim, a forensic investigation game in development. The core is being opened up so that teachers, researchers and other developers can use, check and extend it. Plans below are ordered by priority; dates are intentionally absent.

## Near term

- **Python on PyPI** (`pip install wbsim`) — the bindings and the wheels for Linux, macOS and Windows exist and are tested in CI ([BINDINGS.md](BINDINGS.md)); what remains is the upload with the first release.
- **Browser demo online** — the WebAssembly build and demo page exist (`web/`); publishing them on GitHub Pages is one switch for the maintainer. Next: layered targets and published data drawn next to the model.
- **Validation report with each release** — the report is generated ([VALIDATION_REPORT.md](VALIDATION_REPORT.md)); next is an HTML version attached to releases.
- **English names everywhere** — tissue presets already use English name strings; remaining internal identifiers and the design log are being translated.

## Model work (needs data — contributions welcome)

These are the open questions listed in [MODEL.md](MODEL.md). Each needs a published measurement before it can move from `ESTIMATE` to `CALIBRATED` or `VALIDATION`.

- Cavity tolerance of elastic tissue (Fackler/Hollerman) versus the Janzon & Seeman muscle data.
- Lead bullet deformation against bone.
- Indirect and explosive skull-fracture thresholds (currently placed between published handgun and rifle observations).
- Inferior vena cava upper-segment flow; segment-specific aortic flow.
- Path deflection near rest: the cumulative deflection angle is not meaningful in the last centimetres of a stopping path; a better low-velocity model is needed.

## Unreal Engine simulator plugin

The game contains a free-play simulator built on this core: a crash-test-style dummy with CT-derived internal anatomy, a test barrel, an X-ray slow-motion replay of the physics record, Monte Carlo and A/B comparison. Extracting it into a standalone Unreal Engine 5 plugin (`unreal/`) is planned. It requires separating the simulator from game-specific code and confirming that every bundled asset can be redistributed in source form; it will be published only once it builds and passes its tests on a clean machine.

## Not planned

- Individual survival or lethality predictions.
- Tools for weapon or ammunition selection or optimization against people.
- Bundling copyrighted papers or datasets that cannot be redistributed.
