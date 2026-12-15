#!/usr/bin/env python3
"""Regenerates the documentation figures into a temporary directory and checks that
1. every SVG is well-formed XML with no NaN or infinity in it, and
2. it matches the committed figure in docs/figures, with numbers compared to 0.25 (pixels or data units), so
   last-digit differences of the maths library between platforms do not fail the test.

usage: check_figures.py WBSIM_PLOT DOCS_FIGURES_DIR [--update]"""
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

NUM = re.compile(r"-?\d+(?:\.\d+)?")


def main() -> int:
    exe, ref_dir = sys.argv[1], Path(sys.argv[2])
    update = "--update" in sys.argv[3:]
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([exe, "--figures", tmp], check=True, stdout=subprocess.DEVNULL)
        new = sorted(Path(tmp).glob("*.svg"))
        if not new:
            print("no figures were written")
            return 1
        failed = 0
        for f in new:
            text = f.read_text(encoding="utf-8")
            ET.fromstring(text)  # raises on malformed XML
            if re.search(r"\b(nan|inf)\b", text, re.IGNORECASE):
                print(f"{f.name}: contains nan/inf")
                failed += 1
                continue
            ref = ref_dir / f.name
            if update:
                ref.write_text(text, encoding="utf-8", newline="\n")
                continue
            if not ref.exists():
                print(f"{f.name}: missing in {ref_dir} (run with --update)")
                failed += 1
                continue
            a, b = ref.read_text(encoding="utf-8").replace("\r\n", "\n"), text.replace("\r\n", "\n")
            if NUM.split(a) != NUM.split(b):
                print(f"{f.name}: differs from the committed figure (text or structure); run with --update")
                failed += 1
                continue
            worst = max((abs(float(x) - float(y)) for x, y in zip(NUM.findall(a), NUM.findall(b))), default=0.0)
            if worst > 0.25:
                print(f"{f.name}: a number differs by {worst:g}; run with --update")
                failed += 1
        committed = {p.name for p in ref_dir.glob("*.svg")}
        extra = committed - {p.name for p in new}
        if extra and not update:
            print(f"figures no longer generated: {sorted(extra)}")
            failed += 1
    print(f"{len(new)} figures {'written' if update else 'checked'}, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
