// layered_target.h — a minimal slab target for the examples: tissue layers stacked along +x.
// The library itself only needs a TissueSampler (a function from position to tissue); real
// applications usually back it with a mesh, a voxel atlas or a signed-distance field.
#pragma once

#include "wbsim/BallisticCore.h"

#include <vector>

namespace example {

struct Layer {
    const wb::TissueParams* tissue;
    double thickness;  // m
};

// Callable as a wb::TissueSampler. Returns the tissue at x and the outward normal of the nearest slab face.
struct LayeredTarget {
    std::vector<Layer> layers;

    wb::Sample operator()(const wb::Vec3& p) const {
        if (p.x < 0) return {};
        double x0 = 0;
        for (const Layer& L : layers) {
            const double x1 = x0 + L.thickness;
            if (p.x < x1) {
                const wb::Vec3 n = (p.x - x0 < x1 - p.x) ? wb::Vec3{-1, 0, 0} : wb::Vec3{1, 0, 0};
                return {L.tissue, n};
            }
            x0 = x1;
        }
        return {};  // past the last layer: the projectile has exited
    }
};

}  // namespace example
