// Uses the installed headers and checks the version and one calibrated result.
#include <wbsim/BallisticCore.h>
#include <wbsim/io/scenario.h>

#include <cmath>
#include <cstdio>
#include <cstring>

int main() {
    const wb::Core core;
    const wb::Result r = core.PenetrateHomogeneous(wb::Fmj9(), wb::Gelatin10());
    std::printf("wbsim %s: 9 mm FMJ depth %.4f m\n", wb::Version(), r.depth);
    if (std::strcmp(wb::Version(), WBSIM_VERSION_STRING) != 0) return 1;
    return std::fabs(r.depth - 0.5125) < 0.002 ? 0 : 1;
}
