// SPDX-License-Identifier: MIT
// wbsim/version.h — Library version. Single source of truth: CMake, the C interface and the Python package read it,
// and the test `version_consistent` checks pyproject.toml and CITATION.cff against it. Valid C and C++.
#pragma once

#define WBSIM_VERSION_MAJOR 0
#define WBSIM_VERSION_MINOR 2
#define WBSIM_VERSION_PATCH 0
#define WBSIM_VERSION_STRING "0.2.0"
/** Comparable version number: MAJOR * 10000 + MINOR * 100 + PATCH (0.2.0 -> 200). */
#define WBSIM_VERSION (WBSIM_VERSION_MAJOR * 10000 + WBSIM_VERSION_MINOR * 100 + WBSIM_VERSION_PATCH)

#ifdef __cplusplus
namespace wb {
/** Library version as a string, e.g. "0.2.0". */
inline constexpr const char* Version() { return WBSIM_VERSION_STRING; }
}  // namespace wb
#endif
