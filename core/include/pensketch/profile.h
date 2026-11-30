// Closed profiles in a sketch, for 3D features: the loops its geometry makes
// (lines, arcs and splines joined end to end, or a circle or closed spline on
// its own; construction geometry ignored) and the regions they bound (a loop
// minus the loops directly inside it, which become holes). Portable.
//
// Loops are found as the faces of the planar graph the pieces make (only
// ends that meet join; pieces that cross in their middles are not split), so
// a rectangle with a line across it gives two loops. A loop inside another
// (not touching it) is a hole in the outer one's region, and a region of its own.
#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "pensketch/document.h"
#include "pensketch/primitive.h"

namespace pensketch {

struct ProfileLoop {
    // In order round the loop, each running from its start to its end into
    // the next (arcs and splines turned round where needed; ends made
    // exactly equal). A circle or closed spline is one piece.
    std::vector<Primitive> pieces;
    std::vector<PrimitiveId> sources;  // the sketch geometry each piece is
    std::vector<Vec2> polygon;         // sampled, closed (first point not repeated)
    double area = 0;                   // signed, in sketch mm (y down)
};

struct Region {
    ProfileLoop outer;
    std::vector<ProfileLoop> holes;
    Vec2 inside;        // a point inside the region (not in a hole)
    double area = 0;    // outer minus holes, positive
};

struct ProfileOptions {
    double joinMm = 0.05;    // ends this close meet
    double sampleMm = 1.0;   // polygon segment length for curves
};

// Every loop (one per bounded face of each connected group of pieces).
std::vector<ProfileLoop> findLoops(const Document& doc, const ProfileOptions& opts = {});
// Every region: each loop minus the loops directly inside it.
std::vector<Region> findRegions(const Document& doc, const ProfileOptions& opts = {});
// The region (index) containing p: the innermost one; -1 if none.
int regionAt(const std::vector<Region>& regions, Vec2 p);
// True when p is inside the closed polygon (even-odd).
bool insidePolygon(const std::vector<Vec2>& poly, Vec2 p);
// The loop turned round (pieces reversed and in the opposite order).
ProfileLoop reversedLoop(const ProfileLoop& l);
// A primitive running the other way.
Primitive reversedPiece(const Primitive& p);
// A region's outline as one polygon for filling with the non-zero rule:
// the outer loop, then each hole joined by a zero-width bridge and run the
// other way.
std::vector<Vec2> regionFillPolygon(const Region& r);

// Triangulates a polygon with holes (ear clipping, holes bridged in).
// Points are given as rings (the outer first); returns triangles as indices
// into the rings' points taken in order (ring 0, then ring 1, ...). Rings may
// run either way.
std::vector<std::size_t> triangulate(const std::vector<std::vector<Vec2>>& rings);

}  // namespace pensketch
