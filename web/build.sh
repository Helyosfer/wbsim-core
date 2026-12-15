#!/usr/bin/env bash
# Builds the browser demo: the C interface (src/wbsim_c.cpp) compiled to WebAssembly with Emscripten, plus the static
# page. Output: OUT_DIR (default build-web/) with index.html, app.js, style.css, wbsim.mjs, wbsim.wasm and the
# layered example scenarios (scenarios/*.json) the page offers.
# Needs em++ on PATH (Emscripten SDK), e.g. inside the emscripten/emsdk container:
#   docker run --rm -v "$PWD:/src" -w /src -u "$(id -u):$(id -g)" emscripten/emsdk:7.0.5 web/build.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$here")"
out="${1:-$root/build-web}"
mkdir -p "$out"
exports='["_wbsim_version","_wbsim_abi_version","_wbsim_projectile_count","_wbsim_projectile_name",
"_wbsim_projectile_description","_wbsim_tissue_count","_wbsim_tissue_name","_wbsim_scenario_block","_wbsim_scenario_from_json",
"_wbsim_scenario_free","_wbsim_run_json","_wbsim_profile","_wbsim_monte_carlo","_wbsim_string_free","_malloc","_free"]'
em++ -std=c++17 -O2 -fwasm-exceptions -I"$root/include" "$root/src/wbsim_c.cpp" -o "$out/wbsim.mjs" \
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node -sALLOW_MEMORY_GROWTH=1 \
    -sEXPORTED_FUNCTIONS="$(echo "$exports" | tr -d '\n')" \
    -sEXPORTED_RUNTIME_METHODS='["cwrap","UTF8ToString","stringToNewUTF8","getValue","setValue"]'
cp "$here/index.html" "$here/app.js" "$here/wbsim_api.mjs" "$here/style.css" "$out/"
mkdir -p "$out/scenarios"
for s in head_phantom arm_then_torso oblique_skull custom_expanding; do
    cp "$root/examples/scenarios/$s.json" "$out/scenarios/"
done
echo "web demo written to $out"
