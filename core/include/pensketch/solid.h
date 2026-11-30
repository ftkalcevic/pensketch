// Solids for the 3D view: planar-faced polyhedra (boxes, extruded outlines)
// and cylinders. Kept simple and exact so they can go to Alibre as features
// (a sketch and an extrude) later. World mm, Z up.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "pensketch/camera3d.h"
#include "pensketch/canvas.h"
#include "pensketch/math3d.h"

namespace pensketch {

using SolidId = std::uint64_t;

enum class SolidKind : std::uint8_t { Polyhedron, Cylinder };

struct Solid {
    SolidId id = 0;
    SolidKind kind = SolidKind::Polyhedron;
    // Polyhedron: vertices and faces (vertex indices, counter-clockwise seen
    // from outside; each face planar and convex for now).
    std::vector<Vec3> vertices;
    std::vector<std::vector<int>> faces;
    // Cylinder: the centre of one end, the axis (unit, towards the other
    // end), radius and height.
    Vec3 base;
    Vec3 axis{0, 0, 1};
    double radius = 0;
    double height = 0;

    static Solid box(Vec3 min, Vec3 max);
    // An outline (counter-clockwise in the XY plane at z0) extruded up by height.
    static Solid prism(const std::vector<Vec2>& outline, double z0, double height);
    static Solid cylinder(Vec3 base, Vec3 axis, double radius, double height);

    Box3 bounds() const;
    bool operator==(const Solid& o) const;
};

// A flat piece of the surface, for drawing.
struct Facet {
    std::vector<Vec3> pts;  // a convex polygon, counter-clockwise from outside
    Vec3 normal;
    // Per edge (pts[i] to pts[i+1]): -1 an edge to draw (a crease);
    // -2 never drawn (inside a smooth surface); >= 0 the neighbouring facet
    // in the same mesh: drawn when that one faces away (a silhouette).
    std::vector<int> edge;
};
struct Mesh {
    std::vector<Facet> facets;
};
// Polyhedron faces as they are; cylinders as `segments` side strips and two caps.
Mesh tessellate(const Solid& s, int segments = 48);

struct SolidStyle {
    Color fill{0.70f, 0.76f, 0.86f, 1.f};
    Color edge{0.10f, 0.12f, 0.18f, 1.f};
    double edgeWidthPx = 1.6;
    Color grid{0.82f, 0.82f, 0.86f, 1.f};
};

// Draws solids with flat shading and their visible edges, far faces first
// (enough for separate convex pieces; a depth buffer comes when needed).
// Returns the number of facets drawn.
int drawSolids(Canvas& canvas, const std::vector<Solid>& solids, const Camera3D& cam, const SolidStyle& style = {});
// Draws a triangle mesh (positions, per-vertex normals, triangles) with
// flat shading, far triangles first: the part when Direct3D isn't there.
int drawMesh(Canvas& canvas, const std::vector<Vec3>& positions, const std::vector<Vec3>& normals,
             const std::vector<std::uint32_t>& indices, const Camera3D& cam, const SolidStyle& style = {});
// A grid on the XY plane (z = 0) around the origin, every `stepMm`, and the
// X / Y axes in red / green.
void drawGround(Canvas& canvas, const Camera3D& cam, double halfSizeMm, double stepMm, const SolidStyle& style = {});
// A small X / Y / Z axis triad at a screen point.
void drawAxisTriad(Canvas& canvas, const Camera3D& cam, Vec2 at, double lengthPx);

}  // namespace pensketch
