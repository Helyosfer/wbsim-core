#!/usr/bin/env python3
"""Validate the example scenarios, and wbsim-shot --expand output for each, against schema/scenario.schema.json.

Skips (exit code 77) when the `jsonschema` package is not installed; CI installs it.
usage: check_schema.py <path-to-wbsim-shot> <source-dir>
"""
import glob
import json
import os
import subprocess
import sys

try:
    import jsonschema
except ImportError:
    print("jsonschema not installed: skipping")
    sys.exit(77)

shot, src = sys.argv[1], sys.argv[2]
with open(os.path.join(src, "schema", "scenario.schema.json"), encoding="utf-8") as f:
    schema = json.load(f)
jsonschema.Draft202012Validator.check_schema(schema)
validator = jsonschema.Draft202012Validator(schema)
files = sorted(glob.glob(os.path.join(src, "examples", "scenarios", "*.json")))
if not files:
    sys.exit("no example scenarios found")
failed = 0
for path in files:
    with open(path, encoding="utf-8") as f:
        docs = [("file", json.load(f))]
    out = subprocess.run([shot, "--scenario", path, "--expand"], capture_output=True, text=True, encoding="utf-8")
    if out.returncode != 0:
        print(f"FAIL {path}: wbsim-shot --expand exited with {out.returncode}\n{out.stderr}")
        failed += 1
        continue
    docs.append(("expanded", json.loads(out.stdout)))
    for kind, doc in docs:
        errors = sorted(validator.iter_errors(doc), key=lambda e: list(e.path))
        for e in errors:
            print(f"FAIL {path} ({kind}): {'/'.join(map(str, e.path))}: {e.message}")
        failed += len(errors) > 0
    print(f"ok   {os.path.relpath(path, src)} (file and expanded)")
sys.exit(1 if failed else 0)
