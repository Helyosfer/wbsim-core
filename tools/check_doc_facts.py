#!/usr/bin/env python3
"""Checks that the counts quoted in README.md and docs/APPLICATION.md match the repository, so that the
project description cannot silently drift from the code.

usage: check_doc_facts.py [VALIDATOR_EXECUTABLE]"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def main() -> int:
    unit = sum(p.read_text(encoding="utf-8").count("WB_TEST(") for p in (ROOT / "tests/unit").glob("*.cpp"))
    headers = sorted((ROOT / "include/wbsim").rglob("*.h"))
    lines = sum(len(p.read_text(encoding="utf-8").splitlines()) for p in headers)
    facts = {"unit and property tests": unit}
    errors = []
    for doc in ("README.md", "docs/APPLICATION.md"):
        text = (ROOT / doc).read_text(encoding="utf-8")
        for n in re.findall(r"(\d+) unit and property tests", text):
            if int(n) != unit:
                errors.append(f"{doc}: says {n} unit and property tests, repository has {unit}")
        for n in re.findall(r"(\d+),(\d{3}) lines (?:of headers|of library headers)", text):
            stated = int(n[0]) * 1000 + int(n[1])
            if abs(stated - lines) > 250:
                errors.append(f"{doc}: says ~{stated} header lines, repository has {lines}")
        for n in re.findall(r"in (\d+) modules", text):
            if int(n) != len(headers):
                errors.append(f"{doc}: says {n} modules, repository has {len(headers)} headers")
    if len(sys.argv) > 1:
        out = subprocess.run([sys.argv[1]], capture_output=True, text=True, encoding="utf-8").stdout
        passed = sum(1 for line in out.splitlines() if line.startswith("[PASS]"))
        facts["validation checks"] = passed
        app = (ROOT / "docs/APPLICATION.md").read_text(encoding="utf-8")
        for n in re.findall(r"(\d+) pass/fail checks", app):
            if int(n) != passed:
                errors.append(f"docs/APPLICATION.md: says {n} pass/fail checks, validator reports {passed}")
    for e in errors:
        print("error:", e)
    print("doc facts:", ", ".join([f"{v} {k}" for k, v in facts.items()] + [f"{lines} header lines in {len(headers)} headers"]))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
