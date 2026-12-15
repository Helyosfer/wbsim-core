// SPDX-License-Identifier: MIT
// wbsim/forensics/fall.h — Body fall trajectory (Cross 2006).
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>

namespace wb {

// ---- Body fall trajectory ----
// Cross 2006 (J Forensic Sci) pp. 3-4: H = g*T^2/2 (g = 9.8 m/s^2), D = V*T + d; V horizontal launch speed, d takeoff offset
// (center of mass ~0.5 m from the edge, up to ~0.7 m when thrown). Air resistance is neglected for launches below ~10 m/s.
// The launch angle is not known from the scene: the result is not a single number but a speed range over the range of d.
inline double FallTimeS(double heightM) { return heightM > 0.0 ? std::sqrt(2.0 * heightM / 9.8) : 0.0; }
inline double FallLaunchSpeedMs(double heightM, double horizontalM, double takeoffM)
{
    const double t = FallTimeS(heightM);
    return t > 0.0 ? std::max(0.0, horizontalM - takeoffM) / t : 0.0;
}

} // namespace wb
