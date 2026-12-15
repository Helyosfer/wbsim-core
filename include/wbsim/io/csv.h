// SPDX-License-Identifier: MIT
// wbsim/io/csv.h — Step records of a run as CSV (one row per recorded step).
// Part of wbsim-core. Units: SI. Background: docs/FIGURES.md.
#pragma once

#include <cstdio>
#include <string>

#include "../penetration.h"
#include "scenario.h"

namespace wb {
namespace io {

/** Column names of StepsToCsv, in order. */
inline const char* StepsCsvHeader() {
    return "path_m,x_m,y_m,z_m,velocity_m_s,yaw_deg,force_n,temporary_cavity_radius_m,crush_area_m2,layer,tissue";
}

/** The step records of `r` (Options::recordEvery > 0) as CSV with a header row. Layer indices refer to the
 *  scenario's layers; `tissue` is that layer's tissue name. Numbers use '.' and up to 9 significant digits. */
inline std::string StepsToCsv(const Scenario& sc, const Result& r) {
    std::string out = StepsCsvHeader();
    out += '\n';
    char buf[320];
    for (const StepRecord& k : r.steps) {
        const bool known = k.tissueId >= 0 && static_cast<size_t>(k.tissueId) < sc.layers.size();
        const char* nm = known ? sc.layers[static_cast<size_t>(k.tissueId)].tissue.name : nullptr;
        const std::string name = nm ? nm : "";
        std::snprintf(buf, sizeof buf, "%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d,%s\n", k.s, k.pos.x, k.pos.y,
                      k.pos.z, k.v, Deg(k.psi), k.force, k.cavR, k.crushA, k.tissueId, name.c_str());
        out += buf;
    }
    return out;
}

}  // namespace io
}  // namespace wb
