// A plane in the 3D workspace: every 2D sketch lives on one. Portable.
//
// A plane has an origin, a unit normal (towards the viewer when you look
// straight at it) and an in-plane X axis; its Y axis is normal x X, so
// looking straight at the plane, X is to the right and Y is up.
//
// Two 2D frames are used on a plane:
//   plane mm:  x along X, y along Y (y up), from the origin;
//   sketch mm: the 2D sketch's own frame, x along X and y DOWN (-Y), the
//              same as the page the 2D tools were written for. All sketch
//              data (strokes, geometry, text) is in sketch mm.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "pensketch/camera3d.h"
#include "pensketch/feature.h"
#include "pensketch/geometry.h"
#include "pensketch/math3d.h"

namespace pensketch {

using PlaneId = std::uint64_t;

// The origin planes always exist and keep these ids (in files too).
constexpr PlaneId kPlaneXY = 1;  // the ground: normal +Z, X right, Y up (seen from the top)
constexpr PlaneId kPlaneXZ = 2;  // the front:  normal -Y, X right, Z up (seen from the front)
constexpr PlaneId kPlaneYZ = 3;  // the side:   normal +X, Y right, Z up (seen from the right)
constexpr PlaneId kFirstUserPlane = 4;

struct Plane {
    PlaneId id = 0;
    std::string name;
    Vec3 origin{0, 0, 0};
    Vec3 normal{0, 0, 1};
    Vec3 xAxis{1, 0, 0};
    // On a face of the part: the face it follows when the part is rebuilt.
    bool attached = false;
    FaceTag face;

    // Makes a plane with an orthonormal frame: the normal normalised, and the
    // X axis made square to it (any square direction if xHint is along it).
    static Plane make(PlaneId id, std::string name, Vec3 origin, Vec3 normal, Vec3 xHint);
    // A plane facing the viewer with X along the camera's right: what the
    // screen is, at the depth of the camera's target.
    static Plane facing(const Camera3D& cam, PlaneId id = 0, std::string name = {});

    Vec3 yAxis() const { return cross(normal, xAxis); }
    bool isOrigin() const { return id >= kPlaneXY && id <= kPlaneYZ; }

    // Plane mm (y up) to world, and back (a world point is first dropped
    // square onto the plane).
    Vec3 toWorld(Vec2 planeMm) const { return origin + xAxis * planeMm.x + yAxis() * planeMm.y; }
    Vec2 fromWorld(Vec3 world) const;
    // Sketch mm (y down) to world, and back.
    Vec3 sketchToWorld(Vec2 sketchMm) const { return toWorld({sketchMm.x, -sketchMm.y}); }
    Vec2 worldToSketch(Vec3 world) const {
        const Vec2 p = fromWorld(world);
        return {p.x, -p.y};
    }
    // Signed distance of a world point from the plane (positive on the normal's side).
    double signedDistance(Vec3 world) const { return dot(world - origin, normal); }

    // Where a ray meets the plane: the distance along the ray (>= 0), or
    // nothing if it runs parallel or the plane is behind it.
    std::optional<double> intersect(const Ray3& ray) const;

    bool operator==(const Plane& o) const;
};

// The three origin planes, in id order.
std::vector<Plane> originPlanes();

// The sketch point (mm, y down) on `plane` under a screen point: the ray from
// the camera through it, cast onto the plane. Nothing if the ray misses
// (the plane seen edge-on, or behind the eye).
std::optional<Vec2> screenToSketch(const Camera3D& cam, const Plane& plane, Vec2 screenPx);
// A sketch point drawn on the screen.
Vec2 sketchToScreen(const Camera3D& cam, const Plane& plane, Vec2 sketchMm);

// The camera looking straight at a plane: from its normal side, X to the
// right (exactly when X is level or the normal is vertical, as for the origin
// planes and planes made by the app), target on the plane, scale kept.
Camera3D lookingAt(const Camera3D& from, const Plane& plane, Vec3 target);

// True when the camera looks straight at the plane (within tolDeg).
bool facesPlane(const Camera3D& cam, const Plane& plane, double tolDeg = 0.5);

}  // namespace pensketch
