#!/usr/bin/env python3
"""Determinism guard: the validator's full output must match tests/validate_output.txt exactly.

check_reference.py allows calibrated values to drift by 1 %; this check allows nothing, so that a
compiler, platform or refactoring that changes any printed digit is noticed. If a change is intended,
regenerate the file with --update and explain the change in CHANGELOG.md.

usage: check_output.py <path-to-wbsim_validate> <validate_output.txt> [--update]
"""
import difflib
import subprocess
import sys


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    exe, golden = sys.argv[1], sys.argv[2]
    run = subprocess.run([exe], capture_output=True, text=True, encoding="utf-8")
    got = run.stdout.replace("\r\n", "\n")
    if run.returncode != 0:
        print(got)
        sys.exit(f"validator failed with exit code {run.returncode}")
    if "--update" in sys.argv[3:]:
        with open(golden, "w", encoding="utf-8", newline="\n") as f:
            f.write(got)
        print(f"updated {golden}")
        return
    with open(golden, encoding="utf-8") as f:
        want = f.read().replace("\r\n", "\n")
    if got == want:
        print(f"identical output ({len(got.splitlines())} lines)")
        return
    sys.stdout.writelines(difflib.unified_diff(want.splitlines(True), got.splitlines(True), golden, "validator"))
    sys.exit("validator output differs from the golden file")


if __name__ == "__main__":
    main()
