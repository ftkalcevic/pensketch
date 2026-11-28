// Joining geometry across strokes. A rectangle may be drawn in one stroke or
// four, with corners that overshoot, fall short or are left open; this pass
// makes them the same closed chain. Pure functions on the geometry list.
#pragma once

#include <set>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/primitive.h"

namespace pensketch {

struct JoinOptions {
    double jitterMm = 0.35;  // as in FitOptions: a floor for the gaps below
    // Two loose ends join when the gap is under this fraction of the shorter
    // of their two primitives.
    double gapFraction = 0.25;
    // Lines that cross or would cross are extended or trimmed to meet when
    // each end moves by less than this fraction of its own line.
    double reachFraction = 0.35;
    double minCornerDeg = 15.0;  // lines closer to parallel than this meet end to end instead
};

// Joins the loose ends of the primitives in `movable` (an end is loose when
// no coincident constraint holds it) to nearby loose ends of any primitive,
// moving only movable primitives. Lines meet at their intersection; other
// ends meet halfway. Also handles a line drawn across a corner (a chamfer
// drawn long): the corner is cut back to the line.
// Adds a coincident constraint (id 0, for the caller to number) for each
// join, and removes the ones a cut corner no longer has. Returns how many
// joins were made.
int joinEnds(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints,
             const std::set<PrimitiveId>& movable, const JoinOptions& opts = {});

}  // namespace pensketch
