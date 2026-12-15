// SPDX-License-Identifier: MIT
// Checks the WebAssembly build against the native library's known results. Run after web/build.sh:
//   node web/test.mjs [OUT_DIR]   (default build-web/)
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";

const out = path.resolve(process.argv[2] ?? "build-web");
const { loadWbsim } = await import(pathToFileURL(path.join(out, "wbsim_api.mjs")).href);
const wb = await loadWbsim();

const header = readFileSync(new URL("../include/wbsim/version.h", import.meta.url), "utf8");
assert.equal(wb.version, header.match(/WBSIM_VERSION_STRING "([^"]+)"/)[1]);
assert.equal(wb.projectiles.length, 8);
assert.equal(wb.tissues.length, 24);

// Same numbers as the native build (tests/install consumer and the Python tests): 9 mm FMJ, 1 m of gelatin.
const r = wb.shoot({ projectile: "9mm-fmj", velocity: 0, tissue: "gelatin", length: 1, mcRuns: 200, seed: 7 });
assert.ok(Math.abs(r.result.penetration_depth_m - 0.5125) < 1e-9, `depth ${r.result.penetration_depth_m}`);
assert.ok(Math.abs(r.result.max_temporary_cavity_diameter_m - 0.1002) < 1e-3);
assert.equal(r.result.exited, false);
assert.ok(r.steps.length > 100);
for (let i = 1; i < r.steps.length; ++i) {
    assert.ok(r.steps[i].path > r.steps[i - 1].path);
    assert.ok(r.steps[i].velocity <= r.steps[i - 1].velocity + 1e-9);
}
assert.equal(r.mc.runs, 200);
assert.ok(r.mc.depth.p05 <= r.mc.depth.p50 && r.mc.depth.p50 <= r.mc.depth.p95);

// Errors come back as exceptions with the library's message, not as crashes.
assert.throws(() => wb.shoot({ projectile: "nope", velocity: 0, tissue: "gelatin", length: 1 }), /nope|projectile/i);
const again = wb.shoot({ projectile: "steel-bb", velocity: 180, tissue: "gelatin", length: 0.3 });
assert.ok(again.result.penetration_depth_m > 0.05 && again.result.penetration_depth_m < 0.12);
// Layered scenario files run through wbsim_scenario_from_json, as on the page.
const head = wb.shootScenario(readFileSync(new URL("../examples/scenarios/head_phantom.json", import.meta.url), "utf8"),
                              { mcRuns: 20 });
assert.equal(head.result.layers.length, 5);
assert.equal(head.result.exited, true);
assert.deepEqual([...new Set(head.steps.map((s) => s.layer))], [0, 1, 2, 3, 4]);
const torso = wb.shootScenario(readFileSync(new URL("../examples/scenarios/arm_then_torso.json", import.meta.url), "utf8"));
assert.ok(torso.result.segments.length >= 2, "re-entry gives a second segment");
assert.throws(() => wb.shootScenario('{"wbsim_scenario": 1}'), /target|projectile/i);

console.log(`web demo OK: wbsim ${wb.version}, depth ${r.result.penetration_depth_m.toFixed(4)} m, ` +
            `MC p05-p95 ${r.mc.depth.p05.toFixed(3)}-${r.mc.depth.p95.toFixed(3)} m`);
