// Fitted sketch geometry: lines, arcs and circles, in document millimetres
// (y down, like the ink). These are what later go to Alibre as sketch figures.
#pragma once

#include <cstdint>
#include <vector>

#include "pensketch/geometry.h"
#include "pensketch/stroke.h"

namespace pensketch {

enum class PrimitiveKind : std::uint8_t { Line, Arc, Circle };

using PrimitiveId = std::uint64_t;

// Which point of a primitive a constraint refers to.
enum class PointRef : std::uint8_t { Start, End, Centre };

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
    bool construction = false;  // reserved for step 4

    static Primitive line(Vec2 a, Vec2 b);
    static Primitive circle(Vec2 centre, double radius);
    // Arc through three points (start, any point on the arc, end). Returns a
    // line from a to b when the points are (nearly) collinear.
    static Primitive arcThrough(Vec2 a, Vec2 onArc, Vec2 b);

    bool hasEnds() const { return kind != PrimitiveKind::Circle; }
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

}  // namespace pensketch
