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

// A feature's region points made explicit: empty points (every region that
// isn't inside another) become one point inside each of those regions.
std::vector<Vec2> explicitRegions(const std::vector<Region>& regions, const std::vector<Vec2>& points);

// Whether a feature being made or edited can be kept: it uses at least one
// region of its sketch (`regions`, from findRegions). Why not in *why.
bool featureReady(const Feature& f, const std::vector<Region>& regions, std::string* why = nullptr);

// Joins the corners of features' sketches made before 3D clean up joined
// them: ends within 1e-3 mm get a coincident constraint; a sketch with no
// ink and no constraints at all (as 3D clean up left it) gets the full set
// (outlineConstraints). Returns how many sketches were changed.
int repairFeatureSketches(Design& d);

// Builds every feature. `preview`, if given, replaces the feature with its
// id (or is added at the end when it is new): to show an edit before it is kept.
Regeneration regenerate(const Design& d, GeometryKernel& kernel, const Feature* preview = nullptr);

// The direction a feature goes (unit, world) on a plane.
Vec3 featureDirection(const Feature& f, const Plane& plane);

}  // namespace pensketch
