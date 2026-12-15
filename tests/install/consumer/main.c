/* Uses the installed C interface library. */
#include <stdio.h>
#include <string.h>

#include "wbsim/c/wbsim_c.h"
#include "wbsim/version.h"

int main(void) {
    char err[256];
    wbsim_result r;
    wbsim_scenario* sc = wbsim_scenario_block("9mm-fmj", 0.0, "gelatin", 1.0, err, sizeof err);
    if (!sc || wbsim_run(sc, &r) != WBSIM_OK) return 1;
    wbsim_scenario_free(sc);
    printf("wbsim_c %s: depth %.4f m\n", wbsim_version(), r.penetration_depth_m);
    return strcmp(wbsim_version(), WBSIM_VERSION_STRING) == 0 && r.penetration_depth_m > 0.5 ? 0 : 1;
}
