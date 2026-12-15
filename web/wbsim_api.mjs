// SPDX-License-Identifier: MIT
// Thin JavaScript wrapper over the WebAssembly build of the wbsim C interface (include/wbsim/c/wbsim_c.h).
// Used by the browser demo (app.js) and by web/test.mjs under Node.
import createModule from "./wbsim.mjs";

const STEP_BYTES = 56; // wbsim_step: 6 doubles + 2 int32
const MC_BYTES = 8 + 6 * 9 * 8 + 2 * 8; // wbsim_mc_summary
const ERR_LEN = 512;

export async function loadWbsim(moduleOptions = {}) {
    const M = await createModule(moduleOptions);
    const c = {
        version: M.cwrap("wbsim_version", "number", []),
        abi: M.cwrap("wbsim_abi_version", "number", []),
        projCount: M.cwrap("wbsim_projectile_count", "number", []),
        projName: M.cwrap("wbsim_projectile_name", "number", ["number"]),
        projDesc: M.cwrap("wbsim_projectile_description", "number", ["number"]),
        tissueCount: M.cwrap("wbsim_tissue_count", "number", []),
        tissueName: M.cwrap("wbsim_tissue_name", "number", ["number"]),
        block: M.cwrap("wbsim_scenario_block", "number", ["number", "number", "number", "number", "number", "number"]),
        fromJson: M.cwrap("wbsim_scenario_from_json", "number", ["number", "number", "number"]),
        free: M.cwrap("wbsim_scenario_free", null, ["number"]),
        runJson: M.cwrap("wbsim_run_json", "number", ["number", "number"]),
        profile: M.cwrap("wbsim_profile", "number", ["number", "number", "number", "number"]),
        mc: M.cwrap("wbsim_monte_carlo", "number", ["number", "number", "bigint", "number", "number"]),
        strFree: M.cwrap("wbsim_string_free", null, ["number"]),
    };
    const str = (p) => (p ? M.UTF8ToString(p) : null);

    // make(err) creates a scenario handle (NULL on failure, with the reason in err); fn uses it; it is freed after.
    function withScenario(make, fn) {
        const err = M._malloc(ERR_LEN);
        try {
            const sc = make(err);
            if (!sc) throw new Error(M.UTF8ToString(err) || "invalid scenario");
            try {
                return fn(sc);
            } finally {
                c.free(sc);
            }
        } finally {
            M._free(err);
        }
    }

    function withStrings(strings, fn) {
        const ptrs = strings.map((t) => M.stringToNewUTF8(t));
        try {
            return fn(...ptrs);
        } finally {
            ptrs.forEach((p) => M._free(p));
        }
    }

    const runAll = (every, mcRuns, seed) => (sc) => ({
        result: runJson(sc),
        steps: profile(sc, every),
        mc: mcRuns > 0 ? monteCarlo(sc, mcRuns, seed) : null,
    });

    function runJson(sc) {
        const out = M._malloc(4);
        try {
            const rc = c.runJson(sc, out);
            if (rc !== 0) throw new Error(`wbsim_run_json failed (${rc})`);
            const p = M.getValue(out, "i32");
            const text = M.UTF8ToString(p);
            c.strFree(p);
            return JSON.parse(text);
        } finally {
            M._free(out);
        }
    }

    function profile(sc, every) {
        const n = c.profile(sc, every, 0, 0);
        if (n < 0) throw new Error(`wbsim_profile failed (${n})`);
        const buf = M._malloc(Math.max(1, n) * STEP_BYTES);
        try {
            c.profile(sc, every, buf, n);
            const steps = [];
            for (let i = 0; i < n; ++i) {
                const b = buf + i * STEP_BYTES;
                const d = (k) => M.getValue(b + 8 * k, "double");
                steps.push({
                    path: d(0), velocity: d(1), yaw: d(2), force: d(3), cavityRadius: d(4), crushArea: d(5),
                    layer: M.getValue(b + 48, "i32"),
                });
            }
            return steps;
        } finally {
            M._free(buf);
        }
    }

    function monteCarlo(sc, runs, seed) {
        const buf = M._malloc(MC_BYTES);
        try {
            const rc = c.mc(sc, runs, BigInt(seed), 1, buf);
            if (rc !== 0) throw new Error(`wbsim_monte_carlo failed (${rc})`);
            const stats = (k) => {
                const b = buf + 8 + k * 72;
                const v = (j) => M.getValue(b + 8 * j, "double");
                return { mean: v(0), sd: v(1), min: v(2), p05: v(3), p25: v(4), p50: v(5), p75: v(6), p95: v(7), max: v(8) };
            };
            return {
                runs: M.getValue(buf, "i32"),
                depth: stats(0),
                energy: stats(1),
                cavity: stats(2),
                exitedFraction: M.getValue(buf + 8 + 6 * 72, "double"),
            };
        } finally {
            M._free(buf);
        }
    }

    return {
        version: str(c.version()),
        abi: c.abi(),
        projectiles: Array.from({ length: c.projCount() }, (_, i) => ({ name: str(c.projName(i)), description: str(c.projDesc(i)) })),
        tissues: Array.from({ length: c.tissueCount() }, (_, i) => str(c.tissueName(i))),
        /** Runs one shot into a uniform block. Returns {result, steps, mc} (mc only if mcRuns > 0). */
        shoot({ projectile, velocity, tissue, length, every = 4, mcRuns = 0, seed = 1 }) {
            return withStrings([projectile, tissue], (pp, tp) =>
                withScenario((err) => c.block(pp, velocity, tp, length, err, ERR_LEN), runAll(every, mcRuns, seed)));
        },
        /** Runs a scenario file (docs/SCENARIOS.md) given as JSON text. Same return value as shoot(). */
        shootScenario(json, { every = 4, mcRuns = 0, seed = 1 } = {}) {
            return withStrings([json], (jp) =>
                withScenario((err) => c.fromJson(jp, err, ERR_LEN), runAll(every, mcRuns, seed)));
        },
    };
}
