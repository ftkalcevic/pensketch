// Drawing on from existing geometry. A stroke that starts (or ends) on the
// end of a line or arc is fitted as soon as the pen lifts and joined there:
//   - a line carrying straight on from a line becomes a collinear piece
//     (coincident and parallel, so it lines up exactly);
//   - a curve leaving a line or arc in its direction becomes an arc tangent
//     to it (and a line leaving an arc in its direction is tangent too);
//   - anything leaving at a clear angle is a corner (coincident only).
// Pure functions on the geometry; the ink controller makes it one undo step.
#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/fitting.h"
#include "pensketch/primitive.h"
#include "pensketch/stroke.h"

namespace pensketch {

struct ContinueOptions {
    double snapMm = 3.5;            // document mm; the app sets it from ~3.5 mm on the glass
    double extendAngleDeg = 10.0;   // a line within this of straight on is a continuation
    double tangentAngleDeg = 20.0;  // a curve leaving within this of the end's direction is tangent
};

// An end of a line or arc a stroke can join.
struct EndPoint {
    PrimitiveId id = 0;
    PointRef ref = PointRef::End;
    Vec2 pos;
    Vec2 out;  // unit direction carrying on past the end (away from the primitive)
};

// The nearest line or arc end within maxDist of p, if any.
std::optional<EndPoint> nearestEnd(const std::vector<Primitive>& geometry, Vec2 p, double maxDist);

enum class JoinKind { Corner, Collinear, Tangent };

struct Continuation {
    std::vector<Primitive> primitives;   // the stroke's pieces, ids assigned, source left 0
    std::vector<Constraint> constraints; // joins within the stroke and to the geometry, ids 0
    std::optional<JoinKind> startJoin;   // how the start joined, if it did
    bool endJoined = false;
    bool endTangent = false;             // it arrived smoothly and was made tangent there
};

// Fits `stroke` and joins it to `geometry` where its start or end is within
// snap distance of a free line or arc end. Empty (nullopt) when neither end
// is near geometry or the stroke has no fit: it stays ink until Clean up.
// `newId` hands out primitive ids for the new pieces.
std::optional<Continuation> continueStroke(const std::vector<Primitive>& geometry, const Stroke& stroke,
                                           const std::function<PrimitiveId()>& newId,
                                           const ContinueOptions& opts = {}, const FitOptions& fit = {});

// The arc that leaves `a` in direction `dir` (unit) and best follows `pts`
// (least squares, centre on the normal at a). Ends at the point of the
// circle nearest `endNear`. A line along dir when the points are (nearly)
// straight.
Primitive tangentArcFit(Vec2 a, Vec2 dir, const std::vector<Vec2>& pts, Vec2 endNear);
// The arc that leaves `a` in direction `dir` and passes exactly through `b`.
Primitive tangentArcThrough(Vec2 a, Vec2 dir, Vec2 b);

}  // namespace pensketch
