#!/usr/bin/env python3
"""Regression guard: run the validator and compare every CALIBRATED value with tests/reference.txt.

A calibrated value may not move by more than 1 % without a documented reason; if a change is
intentional, update reference.txt in the same commit and explain it in CHANGELOG.md.

usage: check_reference.py <path-to-wbsim_validate> <reference.txt>
"""
import re
import subprocess
import sys

LINE = re.compile(r"^\[(?:PASS|FAIL)\]\s+(?P<label>.+?)\s+(?P<value>-?\d+\.\d+)\s+(?P<unit>\S*?)\s*target\s+\[")
TOLERANCE = 0.01


def measured(validator):
    out = subprocess.run([validator], capture_output=True, text=True, encoding="utf-8").stdout
    values = {}
    for line in out.splitlines():
        if "(CALIBRATED" not in line:
            continue
        m = LINE.match(line)
        if not m:
            sys.exit(f"cannot parse calibration line: {line}")
        key = f"{m['label'].strip()} [{m['unit']}]"
        if key in values:
            sys.exit(f"duplicate measurement: {key}")
        values[key] = float(m["value"])
    if not values:
        sys.exit("validator produced no CALIBRATED lines")
    return values


def expected(path):
    ref = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            key, value = line.split("\t")
            if key in ref:
                sys.exit(f"duplicate reference line: {key}")
            ref[key] = float(value)
    return ref


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    got, ref = measured(sys.argv[1]), expected(sys.argv[2])
    errors = [f"missing in validator output: {k}" for k in ref if k not in got]
    errors += [f"no reference value for new measurement: {k}" for k in got if k not in ref]
    for k in sorted(set(got) & set(ref)):
        if abs(got[k] - ref[k]) > TOLERANCE * abs(ref[k]):
            errors.append(f"drift: {k}: reference {ref[k]}, now {got[k]}")
    for e in errors:
        print("ERROR", e)
    print(f"{len(ref)} reference values, {len(errors)} problems")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
