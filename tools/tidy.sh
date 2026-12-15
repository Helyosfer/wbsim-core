#!/usr/bin/env bash
# Run clang-tidy (config: .clang-tidy) on every translation unit; needs a build dir with compile_commands.json.
set -euo pipefail
cd "$(dirname "$0")/.."
BUILD=${1:-build-tidy}
CLANG_TIDY=${CLANG_TIDY:-clang-tidy}
if [ ! -f "$BUILD/compile_commands.json" ]; then
    cmake -S . -B "$BUILD" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_CXX_COMPILER=${CXX:-clang++} \
          -DWBSIM_BUILD_CALIBRATION=ON >/dev/null
fi
mapfile -t files < <(git ls-files '*.cpp')
status=0
for f in "${files[@]}"; do
    "$CLANG_TIDY" -p "$BUILD" --quiet "$f" || status=1
done
[ $status -eq 0 ] && echo "clang-tidy: ${#files[@]} files OK"
exit $status
