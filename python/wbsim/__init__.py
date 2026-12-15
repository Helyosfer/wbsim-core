# SPDX-License-Identifier: MIT
"""Python bindings for wbsim-core, a wound ballistics physics core (https://github.com/Helyosfer/wbsim-core).

Pure ctypes over the C interface (include/wbsim/c/wbsim_c.h): no compiled extension module, no dependencies.

    >>> import wbsim
    >>> r = wbsim.shoot("9mm-fmj", "gelatin")
    >>> round(r["penetration_depth_m"], 3)
    0.512

The shared library is looked up in this order: the WBSIM_LIBRARY environment variable, the package directory
(wheels built from pyproject.toml), then the system library path.

Scope: education, research on models, simulation. No individual survival or lethality predictions (see README).
"""

from __future__ import annotations

import ctypes
import ctypes.util
import json as _json
import os
import sys
from typing import Any, Dict, List, Optional, Union

__all__ = [
    "ABI_VERSION",
    "__version__",
    "WbsimError",
    "version",
    "projectiles",
    "tissues",
    "Scenario",
    "shoot",
    "run_scenario",
    "profile",
    "monte_carlo",
]

ABI_VERSION = 1  # must match WBSIM_C_ABI_VERSION


class WbsimError(Exception):
    """Invalid input (the message names the field) or a failure inside the library."""


# ---------------------------------------------------------------- library loading
def _candidates() -> List[str]:
    env = os.environ.get("WBSIM_LIBRARY")
    if env:
        return [env]
    here = os.path.dirname(os.path.abspath(__file__))
    names = {"win32": ["wbsim_c.dll", "libwbsim_c.dll"], "darwin": ["libwbsim_c.dylib"]}.get(
        sys.platform, ["libwbsim_c.so"]
    )
    out = [os.path.join(here, n) for n in names]
    found = ctypes.util.find_library("wbsim_c")
    if found:
        out.append(found)
    return out


def _load() -> ctypes.CDLL:
    errors = []
    for path in _candidates():
        try:
            return ctypes.CDLL(path)
        except OSError as e:
            errors.append(f"{path}: {e}")
    raise ImportError(
        "wbsim: cannot load the wbsim_c shared library. Build it with CMake (target wbsim_c) and set "
        "WBSIM_LIBRARY to its path, or install the package with pip. Tried:\n  " + "\n  ".join(errors)
    )


class _Result(ctypes.Structure):
    _fields_ = [
        ("impact_velocity_m_s", ctypes.c_double),
        ("impact_energy_j", ctypes.c_double),
        ("penetration_depth_m", ctypes.c_double),
        ("residual_velocity_m_s", ctypes.c_double),
        ("residual_mass_kg", ctypes.c_double),
        ("energy_deposited_j", ctypes.c_double),
        ("max_temporary_cavity_diameter_m", ctypes.c_double),
        ("max_cavity_depth_m", ctypes.c_double),
        ("max_yaw_deg", ctypes.c_double),
        ("cumulative_deflection_deg", ctypes.c_double),
        ("permanent_cavity_volume_m3", ctypes.c_double),
        ("expansion_ratio", ctypes.c_double),
        ("exited", ctypes.c_int32),
        ("fragmented", ctypes.c_int32),
        ("bone_events", ctypes.c_int32),
        ("segments", ctypes.c_int32),
    ]


class _Step(ctypes.Structure):
    _fields_ = [
        ("path_m", ctypes.c_double),
        ("velocity_m_s", ctypes.c_double),
        ("yaw_deg", ctypes.c_double),
        ("force_n", ctypes.c_double),
        ("temporary_cavity_radius_m", ctypes.c_double),
        ("crush_area_m2", ctypes.c_double),
        ("layer", ctypes.c_int32),
        ("reserved", ctypes.c_int32),
    ]


_STAT_FIELDS = ["mean", "sd", "min", "p05", "p25", "p50", "p75", "p95", "max"]


class _Stats(ctypes.Structure):
    _fields_ = [(n, ctypes.c_double) for n in _STAT_FIELDS]


_MC_OUTPUTS = [
    "penetration_depth_m",
    "energy_deposited_j",
    "max_temporary_cavity_diameter_m",
    "residual_velocity_m_s",
    "max_yaw_deg",
    "cumulative_deflection_deg",
]


class _McSummary(ctypes.Structure):
    _fields_ = (
        [("runs", ctypes.c_int32), ("reserved", ctypes.c_int32)]
        + [(n, _Stats) for n in _MC_OUTPUTS]
        + [("exited_fraction", ctypes.c_double), ("fragmented_fraction", ctypes.c_double)]
    )


_lib = _load()
_c_char_p = ctypes.c_char_p
_vp = ctypes.c_void_p


def _sig(name: str, restype: Any, *argtypes: Any) -> None:
    f = getattr(_lib, name)
    f.restype = restype
    f.argtypes = list(argtypes)


_sig("wbsim_abi_version", ctypes.c_int)
_sig("wbsim_version", _c_char_p)
_sig("wbsim_projectile_count", ctypes.c_int)
_sig("wbsim_projectile_name", _c_char_p, ctypes.c_int)
_sig("wbsim_projectile_description", _c_char_p, ctypes.c_int)
_sig("wbsim_tissue_count", ctypes.c_int)
_sig("wbsim_tissue_name", _c_char_p, ctypes.c_int)
_sig("wbsim_scenario_from_json", _vp, _c_char_p, ctypes.c_char_p, ctypes.c_size_t)
_sig("wbsim_scenario_block", _vp, _c_char_p, ctypes.c_double, _c_char_p, ctypes.c_double, ctypes.c_char_p, ctypes.c_size_t)
_sig("wbsim_scenario_free", None, _vp)
_sig("wbsim_scenario_to_json", ctypes.c_int, _vp, ctypes.POINTER(_vp))
_sig("wbsim_run", ctypes.c_int, _vp, ctypes.POINTER(_Result))
_sig("wbsim_run_json", ctypes.c_int, _vp, ctypes.POINTER(_vp))
_sig("wbsim_profile", ctypes.c_int, _vp, ctypes.c_int, ctypes.POINTER(_Step), ctypes.c_int)
_sig("wbsim_monte_carlo", ctypes.c_int, _vp, ctypes.c_int, ctypes.c_uint64, ctypes.c_int, ctypes.POINTER(_McSummary))
_sig("wbsim_string_free", None, _vp)

if _lib.wbsim_abi_version() != ABI_VERSION:
    raise ImportError(f"wbsim: library ABI {_lib.wbsim_abi_version()} does not match the bindings ({ABI_VERSION})")


def _check(code: int, what: str) -> int:
    if code < 0:
        kind = {-1: "invalid argument", -2: "invalid scenario", -3: "internal error"}.get(code, "error")
        raise WbsimError(f"{what}: {kind} ({code})")
    return code


def _take_string(fn: Any, handle: Any, what: str) -> str:
    out = _vp()
    _check(fn(handle, ctypes.byref(out)), what)
    try:
        return ctypes.string_at(out.value).decode("utf-8")
    finally:
        _lib.wbsim_string_free(out)


# ---------------------------------------------------------------- public API
def version() -> str:
    """Version of the loaded library, e.g. '0.2.0'."""
    return _lib.wbsim_version().decode()


__version__ = version()
"""Version of the loaded wbsim_c library (same as :func:`version`)."""


def projectiles() -> Dict[str, str]:
    """Projectile presets: name -> description."""
    return {
        _lib.wbsim_projectile_name(i).decode(): _lib.wbsim_projectile_description(i).decode()
        for i in range(_lib.wbsim_projectile_count())
    }


def tissues() -> List[str]:
    """Tissue preset names."""
    return [_lib.wbsim_tissue_name(i).decode() for i in range(_lib.wbsim_tissue_count())]


class Scenario:
    """One shot into a layered target (docs/SCENARIOS.md). Immutable; safe to run repeatedly.

    Create it from a scenario document (dict or JSON text) or with Scenario.block(...)."""

    def __init__(self, scenario: Union[str, Dict[str, Any]]):
        text = scenario if isinstance(scenario, str) else _json.dumps(scenario)
        err = ctypes.create_string_buffer(4096)
        self._h = _lib.wbsim_scenario_from_json(text.encode("utf-8"), err, len(err))
        if not self._h:
            raise WbsimError(err.value.decode("utf-8", "replace"))

    @classmethod
    def block(cls, projectile: str, tissue: str, velocity: Optional[float] = None, length: float = 1.0) -> "Scenario":
        """A homogeneous block of `length` metres of a tissue preset, shot with a projectile preset."""
        self = cls.__new__(cls)
        err = ctypes.create_string_buffer(4096)
        v = 0.0 if velocity is None else float(velocity)
        if velocity is not None and not v > 0.0:
            raise WbsimError(f"velocity must be positive, got {velocity}")
        self._h = _lib.wbsim_scenario_block(projectile.encode(), v, tissue.encode(), float(length), err, len(err))
        if not self._h:
            raise WbsimError(err.value.decode("utf-8", "replace"))
        return self

    def __del__(self) -> None:
        h = getattr(self, "_h", None)
        if h:
            _lib.wbsim_scenario_free(h)
            self._h = None

    def to_dict(self) -> Dict[str, Any]:
        """The scenario with every preset expanded."""
        return _json.loads(_take_string(_lib.wbsim_scenario_to_json, self._h, "scenario_to_json"))

    def run(self) -> Dict[str, Any]:
        """Full result: summary values, per-layer energy, bone events, segments (and the trace if recorded)."""
        return _json.loads(_take_string(_lib.wbsim_run_json, self._h, "run"))

    def summary(self) -> Dict[str, Any]:
        """Summary values only (faster than run(); no JSON)."""
        r = _Result()
        _check(_lib.wbsim_run(self._h, ctypes.byref(r)), "run")
        out: Dict[str, Any] = {name: getattr(r, name) for name, _ in _Result._fields_}
        out["exited"] = bool(out["exited"])
        out["fragmented"] = bool(out["fragmented"])
        return out

    def profile(self, every: int = 1) -> Dict[str, List[float]]:
        """Path profile, one record every `every` integration steps (0.25 mm each): columns as lists."""
        n = _check(_lib.wbsim_profile(self._h, int(every), None, 0), "profile")
        buf = (_Step * max(n, 1))()
        _check(_lib.wbsim_profile(self._h, int(every), buf, n), "profile")
        cols = [name for name, _ in _Step._fields_ if name != "reserved"]
        return {c: [getattr(buf[i], c) for i in range(n)] for c in cols}

    def monte_carlo(self, runs: int = 300, seed: int = 1, threads: int = 1) -> Dict[str, Any]:
        """Shot-to-shot scatter (docs/UNCERTAINTY.md). The result does not depend on `threads`."""
        s = _McSummary()
        _check(_lib.wbsim_monte_carlo(self._h, int(runs), int(seed), int(threads), ctypes.byref(s)), "monte_carlo")
        out: Dict[str, Any] = {"runs": s.runs}
        for name in _MC_OUTPUTS:
            st = getattr(s, name)
            out[name] = {f: getattr(st, f) for f in _STAT_FIELDS}
        out["exited_fraction"] = s.exited_fraction
        out["fragmented_fraction"] = s.fragmented_fraction
        return out


def shoot(projectile: str, tissue: str, velocity: Optional[float] = None, length: float = 1.0) -> Dict[str, Any]:
    """One shot into a homogeneous block; returns the full result (see Scenario.run)."""
    return Scenario.block(projectile, tissue, velocity, length).run()


def run_scenario(scenario: Union[str, Dict[str, Any]]) -> Dict[str, Any]:
    """Runs a scenario document (dict or JSON text)."""
    return Scenario(scenario).run()


def profile(projectile: str, tissue: str, velocity: Optional[float] = None, length: float = 1.0, every: int = 1):
    """Path profile of a block shot (see Scenario.profile)."""
    return Scenario.block(projectile, tissue, velocity, length).profile(every)


def monte_carlo(scenario: Union[str, Dict[str, Any], Scenario], runs: int = 300, seed: int = 1, threads: int = 1):
    """Monte Carlo summary of a scenario (see Scenario.monte_carlo)."""
    sc = scenario if isinstance(scenario, Scenario) else Scenario(scenario)
    return sc.monte_carlo(runs, seed, threads)
