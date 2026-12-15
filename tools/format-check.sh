#!/usr/bin/env bash
# Check (default) or apply (--fix) clang-format on the paths that follow .clang-format.
# The physics header, the validation suite and the calibration tools predate the style file and are excluded.
set -euo pipefail
cd "$(dirname "$0")/.."
CLANG_FORMAT=${CLANG_FORMAT:-clang-format}
mapfile -t files < <(git ls-files 'examples/*.cpp' 'examples/*.c' 'examples/*.h' 'tests/unit/*.cpp' 'tests/unit/*.h' \
    'tests/*.h' 'include/wbsim/io/*.h' 'include/wbsim/c/*.h' 'src/*.cpp' 'bench/*.cpp')
[ ${#files[@]} -eq 0 ] && { echo "no files to check"; exit 0; }
if [ "${1:-}" = "--fix" ]; then
    "$CLANG_FORMAT" -i "${files[@]}"
else
    "$CLANG_FORMAT" --dry-run --Werror "${files[@]}"
    echo "clang-format: ${#files[@]} files OK"
fi
