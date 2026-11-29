// Fitted sketch geometry: lines, arcs and circles, in document millimetres
// (y down, like the ink). These are what later go to Alibre as sketch figures.
#pragma once

#include <cstdint>
#include <vector>

#include "pensketch/geometry.h"
#include "pensketch/stroke.h"

namespace pensketch {

// Spline: a cubic B-spline (see spline.h), open or closed, through no fixed
// points but shaped by its control points; only made on request, never by
// Clean up.
enum class PrimitiveKind : std::uint8_t { Line, Arc, Circle, Spline };

using PrimitiveId = std::uint64_t;

// Which point of a primitive a constraint refers to.
// Whole: the piece itself rather than one of its points (a dimension to a line).
enum class PointRef : std::uint8_t { Start, End, Centre, Whole };

struct Primitive {
    PrimitiveId id = 0;
    PrimitiveKind kind = PrimitiveKind::Line;
    Vec2 a;             // Line: start. Arc: start point.
    Vec2 b;             // Line: end.   Arc: end point.
    Vec2 centre;        // Arc, Circle
    double radius = 0;  // Arc, Circle
    // Arc only: true when the arc runs from a to b in the direction of
    // increasing atan2 angle (in document coordinates).
    bool ccw = true;
    StrokeId source = 0;        // the ink stroke it was fitted from
    // Other strokes it now also stands for (after merging pieces drawn in
    // different strokes). Erasing any of them erases this primitive.
    std::vector<StrokeId> alsoFrom;
    bool construction = false;  // construction geometry: a guide (a mirror line, a centre line), not part of the part
    // Spline only: control points (open: the curve starts at the first and
    // ends at the last, which a and b repeat), and whether it is closed.
    std::vector<Vec2> ctrl;
    bool closed = false;

    static Primitive line(Vec2 a, Vec2 b);
    static Primitive circle(Vec2 centre, double radius);
    // Arc through three points (start, any point on the arc, end). Returns a
    // line from a to b when the points are (nearly) collinear.
    static Primitive arcThrough(Vec2 a, Vec2 onArc, Vec2 b);
    static Primitive spline(std::vector<Vec2> ctrl, bool closed = false);
    void syncEnds();  // spline: a and b from the control points

    bool hasEnds() const { return kind == PrimitiveKind::Line || kind == PrimitiveKind::Arc || (kind == PrimitiveKind::Spline && !closed); }
    bool isRound() const { return kind == PrimitiveKind::Arc || kind == PrimitiveKind::Circle; }
    bool from(StrokeId s) const;  // source or one of alsoFrom
    bool operator==(const Primitive& o) const;
};

// Signed sweep of an arc in radians (positive = ccw). 2*pi for a circle.
double sweep(const Primitive& p);
// Length of a line, arc or circle.
double length(const Primitive& p);
// Point at parameter t in [0,1] along the primitive (circles start at angle 0).
Vec2 pointAt(const Primitive& p, double t);
// A point the constraint can refer to.
Vec2 pointOf(const Primitive& p, PointRef r);
// Unit direction of travel at the start or end (from a towards b).
Vec2 tangentAt(const Primitive& p, PointRef r);
// The primitive as a polyline with segments no longer than maxSegmentMm
// (and at least a few segments for arcs and circles).
std::vector<Vec2> toPolyline(const Primitive& p, double maxSegmentMm);
double distanceTo(const Primitive& p, Vec2 q);
Rect bounds(const Primitive& p);
// The primitive with its start (or end) moved to q, keeping its shape as far
// as it can: a line moves that end, an arc keeps passing through its middle.
Primitive withEndAt(const Primitive& p, PointRef r, Vec2 q);

}  // namespace pensketch
