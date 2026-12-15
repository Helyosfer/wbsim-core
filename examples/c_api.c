/* SPDX-License-Identifier: MIT
 * Using wbsim-core from C (include/wbsim/c/wbsim_c.h, library wbsim_c). Exits 0 on success. */
#include <stdio.h>
#include <stdlib.h>

#include "wbsim/c/wbsim_c.h"

static const char* kScenario = "{ \"wbsim_scenario\": 1,"
                               "  \"projectile\": { \"preset\": \"9mm-fmj\" },"
                               "  \"target\": { \"layers\": ["
                               "    { \"tissue\": \"skin\", \"thickness\": 0.003 },"
                               "    { \"tissue\": \"muscle\", \"thickness\": 0.30 } ] } }";

int main(void) {
    char err[512];
    wbsim_result r;
    wbsim_mc_summary mc;
    wbsim_step steps[8];
    int n;
    wbsim_scenario* block;
    wbsim_scenario* layered;
    wbsim_scenario* bad;

    if (wbsim_abi_version() != WBSIM_C_ABI_VERSION) {
        fprintf(stderr, "ABI mismatch: header %d, library %d\n", WBSIM_C_ABI_VERSION, wbsim_abi_version());
        return 1;
    }
    printf("wbsim %s, %d projectile and %d tissue presets\n", wbsim_version(), wbsim_projectile_count(),
           wbsim_tissue_count());

    /* 1. A homogeneous gelatin block. */
    block = wbsim_scenario_block("9mm-fmj", 0.0, "gelatin", 1.0, err, sizeof err);
    if (!block) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    if (wbsim_run(block, &r) != WBSIM_OK) return 1;
    printf("9 mm FMJ into gelatin: depth %.1f cm, max temporary cavity %.1f cm\n", 100.0 * r.penetration_depth_m,
           100.0 * r.max_temporary_cavity_diameter_m);

    /* 2. A path profile: ask for the count first, then fetch the first records. */
    n = wbsim_profile(block, 200, NULL, 0);
    if (n <= 0 || wbsim_profile(block, 200, steps, 8) != n) return 1;
    printf("profile: %d records every 50 mm; at %.0f mm the bullet moves at %.0f m/s, yaw %.1f deg\n", n,
           1000.0 * steps[1].path_m, steps[1].velocity_m_s, steps[1].yaw_deg);
    wbsim_scenario_free(block);

    /* 3. A layered target from JSON, and its Monte Carlo scatter on 2 threads. */
    layered = wbsim_scenario_from_json(kScenario, err, sizeof err);
    if (!layered) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    if (wbsim_monte_carlo(layered, 200, 1, 2, &mc) != WBSIM_OK) return 1;
    printf("skin + 30 cm muscle, 200 shots: exit velocity p05 %.0f, p50 %.0f, p95 %.0f m/s (exited %.0f%%)\n",
           mc.residual_velocity_m_s.p05, mc.residual_velocity_m_s.p50, mc.residual_velocity_m_s.p95,
           100.0 * mc.exited_fraction);
    wbsim_scenario_free(layered);

    /* 4. Errors are reported, not thrown. */
    bad = wbsim_scenario_block("9mm-fmj", 0.0, "jelly", 1.0, err, sizeof err);
    if (bad) return 1;
    printf("rejected as expected: %s\n", err);
    return 0;
}
