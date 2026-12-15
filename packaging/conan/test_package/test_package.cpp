#include <wbsim/BallisticCore.h>

#include <cstdio>

int main() {
    const wb::Core core;
    const wb::Result r = core.PenetrateHomogeneous(wb::Fmj9(), wb::Gelatin10());
    std::printf("wbsim-core %s: 9 mm FMJ in gelatin, depth %.3f m\n", wb::Version(), r.depth);
    return r.depth > 0.5 ? 0 : 1;
}
