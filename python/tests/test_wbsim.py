# SPDX-License-Identifier: MIT
"""Tests of the Python bindings. Plain asserts, no pytest needed:  python python/tests/test_wbsim.py
Needs WBSIM_LIBRARY (path of the wbsim_c library) unless the package was installed with pip."""

import json
import math
import os
import sys
import threading

if os.environ.get("WBSIM_LIBRARY"):  # source checkout with a CMake-built library; else use the installed package
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import wbsim  # noqa: E402

SOURCE = os.environ.get("WBSIM_SOURCE_DIR", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


def test_presets():
    p = wbsim.projectiles()
    assert "9mm-fmj" in p and "steel-bb" in p and len(p) == 8
    t = wbsim.tissues()
    assert "gelatin" in t and "skull_vault" in t and len(t) == 24
    assert wbsim.version().count(".") == 2
    assert wbsim.__version__ == wbsim.version()


def test_block_matches_known_calibration():
    # Steel sphere at 180 m/s in 10 % gelatin: 86 mm (calibrated to Jussila 2004: 85 mm; docs/MODEL.md).
    r = wbsim.shoot("steel-bb", "gelatin", velocity=180, length=0.5)
    assert abs(r["penetration_depth_m"] - 0.086) < 0.002, r["penetration_depth_m"]
    assert not r["exited"]
    # 9 mm FMJ: peak temporary cavity 10.0 cm (Keys 2015, validation).
    r = wbsim.shoot("9mm-fmj", "gelatin")
    assert abs(r["max_temporary_cavity_diameter_m"] - 0.100) < 0.003


def test_summary_equals_full_result():
    sc = wbsim.Scenario.block("556-m193", "muscle", length=0.3)
    s, r = sc.summary(), sc.run()
    for k in ("penetration_depth_m", "residual_velocity_m_s", "energy_deposited_j", "max_yaw_deg"):
        assert s[k] == r[k], k
    assert s["exited"] == r["exited"]


def test_energy_is_conserved():
    r = wbsim.shoot("45-fmj", "muscle", length=0.2)
    assert r["exited"]
    layer_sum = sum(L["energy_j"] for L in r["layers"])
    assert math.isclose(layer_sum, r["energy_deposited_j"], rel_tol=1e-9)
    assert math.isclose(r["impact_energy_j"], 0.5 * 0.0149 * 255.0**2, rel_tol=0.01)


def test_profile_is_monotone():
    p = wbsim.profile("9mm-fmj", "gelatin", every=20)
    v, s = p["velocity_m_s"], p["path_m"]
    assert len(v) > 50 and len(v) == len(s)
    assert all(b <= a for a, b in zip(v, v[1:]))
    assert all(b > a for a, b in zip(s, s[1:]))
    assert all(L == 0 for L in p["layer"])


def test_scenario_files_round_trip():
    for name in ("gelatin_block", "head_phantom", "arm_then_torso"):
        with open(os.path.join(SOURCE, "examples", "scenarios", name + ".json"), encoding="utf-8") as f:
            doc = json.load(f)
        a = wbsim.Scenario(doc)
        b = wbsim.Scenario(a.to_dict())  # expanded form loads back to the same scenario
        ra, rb = a.run(), b.run()
        assert ra.pop("projectile") == doc["projectile"]["preset"] and rb.pop("projectile") == "custom"
        assert ra == rb, name


def test_invalid_input_is_reported():
    for bad in (
        lambda: wbsim.shoot("9mm-fmj", "jelly"),
        lambda: wbsim.shoot("no-such-bullet", "gelatin"),
        lambda: wbsim.shoot("9mm-fmj", "gelatin", length=-1),
        lambda: wbsim.shoot("9mm-fmj", "gelatin", velocity=-5),
        lambda: wbsim.run_scenario('{"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layerz": []}}'),
        lambda: wbsim.run_scenario("{not json"),
    ):
        try:
            bad()
        except wbsim.WbsimError as e:
            assert str(e), "empty message"
        else:
            raise AssertionError("invalid input was accepted")
    try:
        wbsim.shoot("9mm-fmj", "jelly")
    except wbsim.WbsimError as e:
        assert "jelly" in str(e) and "target.layers[0].tissue" in str(e)


def test_monte_carlo_threads_and_seed():
    sc = wbsim.Scenario.block("9mm-fmj", "gelatin")
    a = sc.monte_carlo(runs=60, seed=3, threads=1)
    b = sc.monte_carlo(runs=60, seed=3, threads=4)
    c = sc.monte_carlo(runs=60, seed=4)
    assert a == b
    assert a != c
    d = a["penetration_depth_m"]
    assert d["min"] <= d["p05"] <= d["p50"] <= d["p95"] <= d["max"]


def test_concurrent_use_of_one_scenario():
    sc = wbsim.Scenario.block("9mm-jhp", "gelatin")
    ref = sc.summary()
    results = []
    threads = [threading.Thread(target=lambda: results.append(sc.summary())) for _ in range(8)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    assert len(results) == 8 and all(r == ref for r in results)


if __name__ == "__main__":
    tests = [(n, f) for n, f in sorted(globals().items()) if n.startswith("test_") and callable(f)]
    for name, fn in tests:
        fn()
        print(f"[PASS] {name}")
    print(f"{len(tests)} tests passed")
