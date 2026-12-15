#!/usr/bin/env python3
"""Checks that every place that states the version agrees with include/wbsim/version.h:
CMake's project version (argument), pyproject.toml, CITATION.cff and a CHANGELOG section.

usage: check_version.py [CMAKE_PROJECT_VERSION]"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def grab(path: str, pattern: str) -> str:
    m = re.search(pattern, (ROOT / path).read_text(encoding="utf-8"), re.MULTILINE)
    return m.group(1) if m else "(missing)"


def main() -> int:
    h = (ROOT / "include/wbsim/version.h").read_text(encoding="utf-8")
    parts = [re.search(rf"#define WBSIM_VERSION_{k} (\d+)", h).group(1) for k in ("MAJOR", "MINOR", "PATCH")]
    version = ".".join(parts)
    found = {
        "version.h WBSIM_VERSION_STRING": grab("include/wbsim/version.h", r'#define WBSIM_VERSION_STRING "([^"]+)"'),
        "pyproject.toml": grab("pyproject.toml", r'^version = "([^"]+)"'),
        "CITATION.cff": grab("CITATION.cff", r"^version: (\S+)"),
        "CHANGELOG.md section": grab("CHANGELOG.md", rf"^## \[({re.escape(version)})\]"),
    }
    if len(sys.argv) > 1:
        found["CMake project()"] = sys.argv[1]
    bad = {k: v for k, v in found.items() if v != version}
    for k, v in bad.items():
        print(f"{k}: {v} (expected {version})")
    print(f"version {version}: {'consistent' if not bad else 'INCONSISTENT'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
