# wbsim (Python)

Python bindings for [wbsim-core](https://github.com/Helyosfer/wbsim-core), an open wound ballistics physics core
in which every constant is labelled as calibrated, validated, sourced or estimated. Pure `ctypes` over the
library's C interface: no compiled extension module and no runtime dependencies.

```python
import wbsim

r = wbsim.shoot("9mm-fmj", "gelatin")                 # one shot into 1 m of 10 % gelatin
print(r["penetration_depth_m"], r["max_temporary_cavity_diameter_m"])

sc = wbsim.Scenario({                                  # a layered target (docs/SCENARIOS.md)
    "wbsim_scenario": 1,
    "projectile": {"preset": "9mm-fmj"},
    "target": {"layers": [{"tissue": "skin", "thickness": 0.003},
                          {"tissue": "muscle", "thickness": 0.30}]},
})
print(sc.summary()["residual_velocity_m_s"])
print(sc.monte_carlo(runs=500, seed=1, threads=4)["penetration_depth_m"]["p50"])
profile = sc.profile(every=4)                          # columns: path_m, velocity_m_s, yaw_deg, force_n, ...
```

Intended for education, research on models and simulation. It makes no individual survival or lethality
predictions. Documentation: [docs/BINDINGS.md](https://github.com/Helyosfer/wbsim-core/blob/main/docs/BINDINGS.md).
