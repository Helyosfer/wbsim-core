# Tutorial 3: from injury to a bleeding timeline

You will follow one shot from the path through tissue to the tissue it devitalizes, the bleeding sources it opens and
the blood loss over time, and see what a tourniquet changes. About 15 minutes. It assumes the build from
[Tutorial 1](01-gelatin-block.md).

> **Scope.** This chain is a model of *population-level mechanisms* for teaching and research. Its timings come from
> physiology constants and published group data; they are not a prediction for any individual, and the project does
> not produce survival or lethality estimates ([README](../../README.md#scope-and-ethics)).

## 1. The program

[`examples/bleeding_timeline.cpp`](../../examples/bleeding_timeline.cpp) shoots a 9 mm bullet through a thigh
modelled as layers: 3 mm skin, 3 cm muscle, an 8 mm femoral artery, 3 cm muscle. The steps are the library's
public API:

```cpp
const Result r = core.Penetrate(Fmj9(360.0), thigh, {0, 0, 0}, {1, 0, 0}, opt);       // 1. the path
const std::vector<OrganDamage> damage = AssessDamage(core.K, r, byId);              // 2. devitalized tissue
const std::vector<BleedingSource> sources = FindBleedingSources(bc, r, damage, byId); // 3. bleeding sources
BleedingTimeline t = SimulateBleeding(bc, sources, scenario);                       // 4. blood loss over time
```

```sh
build/examples/example_bleeding_timeline
```

```text
Injury (9 mm FMJ, 360 m/s, thigh)
  skin             path  0.3 cm  energy    18 J  devitalized   3.7 g
  muscle           path  6.0 cm  energy    87 J  devitalized  25.6 g
  femoral_artery   path  0.8 cm  energy    11 J  devitalized   2.4 g
  bleeding source: femoral_artery    350 mL/min (limb)

No tourniquet:
  blood volume 4.9 L, total loss 2.94 L
  ATLS class II at 2.1 min, class III at 4.2 min, class IV at 5.8 min (-1 = not reached)

Tourniquet at 2 min:
  blood volume 4.9 L, total loss 0.70 L
  ATLS class II at -1.0 min, class III at -1.0 min, class IV at -1.0 min (-1 = not reached)
```

## 2. Devitalized tissue

`AssessDamage` adds two mechanisms ([MODEL.md](../MODEL.md)):

- **crush**: tissue in the bullet's projected area along the path;
- **stretch**: tissue around the path stretched by the temporary cavity beyond its failure strain. Elastic tissue
  like muscle tolerates a lot of stretch; liver, spleen and kidney do not, which is why the same bullet devitalizes
  several times more tissue in liver than in muscle (see the "Devitalized tissue" section of
  [VALIDATION_REPORT.md](../VALIDATION_REPORT.md)).

The muscle-stretch share is one of the documented **open issues**: Fackler and Hollerman describe it as negligible
for handgun bullets, while the calibration to Janzon's data gives about 0.29.

## 3. Bleeding sources

Only tissues with a known blood supply open a source: here the femoral artery. Its initial rate is the flow through
the hole (an orifice equation whose discharge coefficient is calibrated to a pig femoral-injury model, Kheirabadi
2009), capped by the inflow to the limb (350 mL/min) and by cardiac output. Plain muscle opens no source, because
the model has no data for its bleeding and does not hide an assumption there.

## 4. The timeline and the tourniquet

`SimulateBleeding` integrates the loss and reports when it crosses the ATLS classes of haemorrhage (II: 15 %,
III: 30 %, IV: 40 % of blood volume). With the source left alone, class III is crossed after about 4 minutes. A
tourniquet at 2 minutes stops the limb source, so the loss stays at 0.70 L, below class II.

This is the mechanism behind the emphasis on early tourniquets in trauma care. The checks
`Kragh: tourniquet before shock -> no shock` and `Kragh: tourniquet after shock -> shock` in the validation report
compare it with the published finding (Kragh et al.) in qualitative form; the timings themselves are labelled
CONSISTENCY, not VALIDATION, because no dataset measures them directly.

## 5. Try it yourself

- Change the tourniquet time (`sc.tourniquetTime`, seconds) and find the latest time that keeps the loss below
  class III.
- Replace the femoral artery with `Liver()` and observe that a tourniquet has no effect (the source is not on a
  limb), as the check `Liver: tourniquet has no effect` expects.
- Read the bleeding constants in [PARAMETERS.md](../PARAMETERS.md) and note which ones are ESTIMATE: that is where
  new data would help most.

Back to the [documentation index](../../README.md#documentation).
