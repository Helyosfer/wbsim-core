// SPDX-License-Identifier: MIT
// wbsim/damage.h — Devitalized tissue and AAST organ injury grades (AssessDamage).
// Part of wbsim-core. Units: SI. Labels and sources: docs/MODEL.md, docs/REFERENCES.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "penetration.h"

namespace wb {

// ---------------------------------------------------------------- damage
// Devitalized tissue = crush zone + temporary-cavity stretch zone (Fackler: two mechanisms).
//  Crush zone mass: max(ρ·V_crush, (1 − cavity_share)·k·E)   [Jussila k; Janzon share]
//  Stretch zone mass: ρ·V_stretch   [tissue tolerance ε_tol; calibrated to Janzon 40% for muscle]
struct OrganDamage {
    int id = 0;
    const char* name = "";
    double path = 0, energy = 0;          // m, J
    double crushVol = 0, stretchVol = 0;  // m³
    double devitalizedMass = 0;           // kg
    double fraction = -1;                 // fraction of organ mass (−1 if organMass is unknown)
    double lacerationDepth = 0;           // m, farthest point from the surface along the path + devitalized-tissue radius (lower bound)
    int aastGrade = 0;                    // 0 = not applicable
    ETear tear = ETear::None;
    bool elastic = true;
};

// Devitalized tissue is limited by the volume the tissue occupies. groupOf[id] = region group the id belongs to (−1: unlimited),
// groupCapKg[g] = group mass (in a layered phantom, the organ the layer represents; in a 3D model, geometric intersection volume × ρ).
// If a group's total devitalized tissue exceeds its capacity, its members are scaled down by the same ratio. Without limits, results are unchanged.
struct DamageLimits {
    std::vector<int> groupOf;
    std::vector<double> groupCapKg;
};

// tissuesById[id] → parameters for that id (may be nullptr). Result: one record per tissue traversed.
inline std::vector<OrganDamage> AssessDamage(const Constants& K, const Result& r,
                                             const std::vector<const TissueParams*>& tissuesById,
                                             const DamageLimits* limits = nullptr) {
    std::vector<OrganDamage> out;
    for (int id = 0; id < (int)tissuesById.size() && id < (int)r.pathByTissue.size(); ++id) {
        const TissueParams* T = tissuesById[id];
        if (!T || r.pathByTissue[id] <= 0.0 || T->bone) continue;
        OrganDamage d;
        d.id = id; d.name = T->name; d.path = r.pathByTissue[id]; d.energy = r.energyByTissue[id];
        d.crushVol = r.crushVolByTissue[id]; d.stretchVol = r.stretchVolByTissue[id];
        d.tear = T->tear; d.elastic = T->elastic;
        const double crushZone = std::fmax(T->rho * d.crushVol, (1.0 - K.cavityShareMuscle) * K.devitPerJ * d.energy);
        d.devitalizedMass = crushZone + T->rho * d.stretchVol;
        out.push_back(d);
    }
    // Capacity limit
    if (limits) {
        std::vector<double> sum(limits->groupCapKg.size(), 0.0);
        for (const auto& d : out)
            if (d.id < (int)limits->groupOf.size()) { const int g = limits->groupOf[d.id]; if (g >= 0 && g < (int)sum.size()) sum[g] += d.devitalizedMass; }
        for (auto& d : out) {
            if (d.id >= (int)limits->groupOf.size()) continue;
            const int g = limits->groupOf[d.id];
            if (g < 0 || g >= (int)sum.size()) continue;
            const double cap = limits->groupCapKg[g];
            if (cap > 0.0 && sum[g] > cap) d.devitalizedMass *= cap / sum[g];
        }
    }
    for (auto& d : out) {
        const int id = d.id;
        const TissueParams* T = tissuesById[id];
        if (T->organMass > 0) d.fraction = std::fmin(1.0, d.devitalizedMass / T->organMass);
        // Laceration depth: half the chord for a perforating path, the whole path if the projectile stops inside; + equivalent radius of devitalized tissue
        const bool stopsInside = r.lastSByTissue[id] >= r.depth - 1e-6 && !r.exited && r.vEnd <= 1.0;
        const double geo = stopsInside ? d.path : 0.5 * d.path;
        const double rDev = d.path > 0 ? std::sqrt(d.devitalizedMass / (T->rho * kPi * d.path)) : 0.0;
        d.lacerationDepth = geo + rDev;
        // AAST 2018 (Kozar et al.): liver/spleen I <1 cm, II 1–3 cm, III >3 cm;
        // liver IV parenchymal damage 25–75%, V >75% (IV/V mapping for spleen ESTIMATE). Kidney II ≤1 cm, III >1 cm, IV collecting system.
        const double cm = d.lacerationDepth * 100.0;
        if (T->aast == 1 || T->aast == 2) {
            d.aastGrade = cm < 1.0 ? 1 : (cm <= 3.0 ? 2 : 3);
            if (d.fraction >= 0.25) d.aastGrade = 4;
            if (d.fraction > 0.75) d.aastGrade = 5;
        } else if (T->aast == 3) {
            d.aastGrade = cm <= 1.0 ? 2 : 3;
        }
    }
    // Kidney IV: if the path passed through tissue tagged as collecting system
    bool collecting = false;
    for (int id = 0; id < (int)tissuesById.size() && id < (int)r.pathByTissue.size(); ++id)
        if (tissuesById[id] && (tissuesById[id]->tags & TagCollectingSystem) && r.pathByTissue[id] > 0) collecting = true;
    if (collecting) for (auto& d : out) if (tissuesById[d.id]->aast == 3) d.aastGrade = std::max(d.aastGrade, 4);
    return out;
}

} // namespace wb
