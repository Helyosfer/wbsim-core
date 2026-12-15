# Performance

The integrator takes fixed 0.25 mm steps. One step costs about 55 ns on a current desktop CPU, so a complete
handgun shot into a 1 m gelatin block (about 2,000 steps) takes about 0.1 ms, and 1,000 Monte Carlo shots through a
head phantom take about 35 ms on one core.

## Benchmark

`wbsim-bench` (in `bench/`, no dependencies) repeats each case 25 times and reports the median:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target wbsim-bench
build-release/bench/wbsim-bench          # add --json for machine-readable output
```

Baseline: AMD Ryzen 7 9700X, Linux, GCC 15.2, `-O3` (CMake Release):

| Case | What | Median | Steps | ns/step |
|---|---|---|---|---|
| `gelatin_9mm_fmj` | 9 mm FMJ, 1 m gelatin, stops at ~51 cm | 114 µs | 2,050 | 55.6 |
| `muscle_556_m193` | 5.56 mm M193, 30 cm muscle (yaw, fragmentation, perforation) | 58 µs | 1,014 | 56.9 |
| `gelatin_9mm_trace` | as the first case, recording every step | 116 µs | 2,050 | 56.8 |
| `head_phantom_layers` | 9 mm FMJ through a 5-layer head phantom | 36 µs | 647 | 55.4 |
| `mc_head_100` | Monte Carlo, 100 shots through the head phantom | 3.60 ms | 64,609 | 55.7 |
| `mc_head_100_4threads` | the same on 4 threads (identical result) | 0.94 ms | 64,609 | 14.6 |

CI runs the benchmark on every pull request and shows the table in the job summary. It is a report, not a gate:
shared runners are too noisy to compare timings.

## Changes in this phase

All of these leave every result bit-identical (checked by comparing the full JSON output of `wbsim-shot`, with
traces, and `wbsim-mc` for every preset and example scenario against the previous version).

| Change | Effect |
|---|---|
| The yaw growth factor e^(dx/Lg_eff) is computed once per tissue instead of once per step | −6 % per step |
| The step trace is reserved up front (capped at 16,384 records) | recording every step: 166 → 116 µs (−30 %) |
| `mc::RunMonteCarlo(..., threads)` runs shots on `std::thread`s | 3.8× on 4 threads; the result does not depend on the thread count |
| `mc::SimulateShot(..., seed, i)` | any single shot of a run can be reproduced alone |

Parallel runs need a sampler that is safe to call from several threads at once. Samplers that only read shared
data (like `io::LayerSampler`) are. The threaded path is checked with ThreadSanitizer.

## Memory

A `Result` holds seven per-tissue arrays of `Options::maxTissueId` doubles (default 64, so about 3.5 kB) and, when
`Options::recordEvery > 0`, one 80-byte `StepRecord` per N steps. A full trace of a 9 mm shot into gelatin (2,050 steps)
is therefore about 160 kB; `recordEvery = 10` (one record per 2.5 mm) brings it to 16 kB. A decimated trace is exactly every N-th
record of the full trace (unit test `penetration.decimated_trace_is_a_subsample_of_the_full_trace`).

## Adaptive step size: deferred

The plan included an optional adaptive step. It was measured and not implemented, for two reasons:

- **There is little to gain.** A whole shot takes ~0.1 ms. Even a 4× larger step would save microseconds, while
  bone plates (6 mm), skin (3–4 mm) and the yaw transition need small steps anyway.
- **The constants were calibrated at 0.25 mm.** The method is first order, and with a larger step the 5.56 mm
  result moves by up to 2 % ([VALIDATION.md](VALIDATION.md#step-size-convergence)). An adaptive scheme would need its
  own error control and a recalibration check, and would add a second integration path to maintain, all for a
  speed-up that no current use needs.

If batch workloads (large Monte Carlo runs in Python, or a browser demo) need more speed, threads already scale
nearly linearly, and the next step would be a second-order integrator with recalibration, not an adaptive step.
