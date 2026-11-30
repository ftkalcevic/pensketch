// Rebuilding the part from the design's features, in order, through the
// geometry kernel. Portable. A feature that can't be built (its sketch or
// regions are gone, or the kernel refuses it) is flagged and the rest carry on.
// Planes on faces of the part follow their faces as it is rebuilt.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "pensketch/design.h"
#include "pensketch/kernel.h"
#include "pensketch/profile.h"

namespace pensketch {

struct Regeneration {
    KernelMesh mesh;
    std::vector<FeatureResult> results;  // one per feature, in order
    std::vector<Plane> movedPlanes;      // planes on faces, where their faces are now
    const FeatureResult* resultFor(FeatureId id) const;
};

// The kernel input for a feature on a plane: its regions, direction and
// extent. Nothing (and why in *error) if its sketch or regions are gone.
std::optional<FeatureInput> featureInput(const Design& d, const Feature& f, const Plane& plane,
                                         std::string* error = nullptr);

// The regions of a feature's sketch it uses (indices into regions), found
// again from its stored points. Empty points: every region that isn't inside another.
std::vector<int> chosenRegions(const std::vector<Region>& regions, const std::vector<Vec2>& points);

// Builds every feature. `preview`, if given, replaces the feature with its
// id (or is added at the end when it is new): to show an edit before it is kept.
Regeneration regenerate(const Design& d, GeometryKernel& kernel, const Feature* preview = nullptr);

// The direction a feature goes (unit, world) on a plane.
Vec3 featureDirection(const Feature& f, const Plane& plane);

}  // namespace pensketch
