// SPDX-License-Identifier: MIT
// Unit-test runner: `wbsim_unit` runs every suite, `wbsim_unit vec3 tissue` only the named ones.
#include "harness.h"

int main(int argc, char** argv) { return wbtest::RunAll(argc, argv); }
