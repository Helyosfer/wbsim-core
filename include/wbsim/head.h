// SPDX-License-Identifier: MIT
// wbsim/head.h — Head trajectory classes and published outcome rates (ClassifyHead).
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <cstdint>
#include <vector>

#include "penetration.h"

namespace wb {

// Head trajectory class and published outcome rates (Gressot 2014, 119 patients, post-resuscitation; Kelly 2021).
enum class EHeadTrajectory : uint8_t { None, Unihemispheric, Bifrontal, Bihemispheric, PosteriorFossa };

struct HeadOutcome {
    EHeadTrajectory trajectory = EHeadTrajectory::None;
    bool transventricular = false, brainstem = false;
    int baylorTrajectoryPoints = 0;  // 2: posterior fossa or bihemispheric (pure bifrontal excluded)
    double mortalityGressot = -1;    // mortality of the class, Gressot 2014 Table 3
    int baylorScore = -1;            // if patient variables are given
    double mortalityBaylor = -1;     // Gressot: 0–1 ~25%, 2 ~50%, 3–5 ~75%
};

struct PatientVars { int age = -1; int gcs = -1; int pupilsReactive = -1; }; // -1 = unknown

inline HeadOutcome ClassifyHead(const Result& r, const std::vector<const TissueParams*>& tissuesById, const PatientVars& pv = {}) {
    HeadOutcome h;
    uint32_t hit = 0, hitNonFrontalHemi = 0;
    for (int id = 0; id < (int)tissuesById.size() && id < (int)r.pathByTissue.size(); ++id) {
        const TissueParams* T = tissuesById[id];
        if (!T || r.pathByTissue[id] <= 0) continue;
        hit |= T->tags;
        if ((T->tags & (TagHemiL | TagHemiR)) && !(T->tags & TagFrontal)) hitNonFrontalHemi |= T->tags;
    }
    if (!(hit & (TagHemiL | TagHemiR | TagPosteriorFossa | TagBrainstem))) return h;
    h.transventricular = (hit & TagVentricle) != 0;
    h.brainstem = (hit & TagBrainstem) != 0;
    const bool both = (hit & TagHemiL) && (hit & TagHemiR);
    if (hit & (TagPosteriorFossa | TagBrainstem)) { h.trajectory = EHeadTrajectory::PosteriorFossa; h.mortalityGressot = 0.75; }
    else if (both && !hitNonFrontalHemi) { h.trajectory = EHeadTrajectory::Bifrontal; h.mortalityGressot = 0.389; }
    else if (both) { h.trajectory = EHeadTrajectory::Bihemispheric; h.mortalityGressot = 0.676; }
    else { h.trajectory = EHeadTrajectory::Unihemispheric; h.mortalityGressot = 0.327; }
    h.baylorTrajectoryPoints = (h.trajectory == EHeadTrajectory::PosteriorFossa || h.trajectory == EHeadTrajectory::Bihemispheric) ? 2 : 0;
    if (pv.age >= 0 && pv.gcs >= 0 && pv.pupilsReactive >= 0) {
        h.baylorScore = (pv.age > 35 ? 1 : 0) + (pv.gcs <= 4 ? 1 : 0) + (pv.pupilsReactive ? 0 : 1) + h.baylorTrajectoryPoints;
        h.mortalityBaylor = h.baylorScore <= 1 ? 0.25 : (h.baylorScore == 2 ? 0.50 : 0.75);
    }
    return h;
}

} // namespace wb
