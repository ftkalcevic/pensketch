// Picking in the 3D workspace: what is under a screen point. A ray from the
// camera through the point is tested against sketch geometry (on screen,
// within a few pixels), planar faces of solids, and the planes' display
// squares. Portable.
#pragma once

#include <cstdint>
#include <array>
#include <optional>
#include <vector>

#include "pensketch/camera3d.h"
#include "pensketch/design.h"
#include "pensketch/kernel.h"
#include "pensketch/plane.h"
#include "pensketch/solid.h"

namespace pensketch {

// The ray through a screen point, starting far enough back that nothing in
// front of an orthographic camera is missed.
Ray3 pickRay(const Camera3D& cam, Vec2 screenPx);

// Where a ray meets a solid's face: distance along the ray and which face.
// Polyhedron faces are numbered as in Solid::faces; a cylinder's are 0 (the
// base end), 1 (the far end) and 2 (the round side, not planar).
struct FaceHit {
    double t = 0;
    int face = -1;
    Vec3 point;
    Vec3 normal;  // outward
};
std::optional<FaceHit> raySolid(const Ray3& ray, const Solid& s);

// A planar face as a plane: origin at the face's centre, normal outward, X
// level where it can be (so the camera can look straight at it with X to the
// right). Nothing for a face that isn't planar.
std::optional<Plane> facePlane(const Solid& s, int face);
// The face's outline in world mm (a cylinder end as a polygon), for highlighting.
std::vector<Vec3> faceOutline(const Solid& s, int face, int segments = 48);

// Where a ray meets a plane's display square (half side `halfSize`).
std::optional<double> rayPlaneSquare(const Ray3& ray, const Plane& plane, double halfSize);

// Where a ray meets the part's mesh: distance and which face (index into mesh.faces).
struct MeshHit {
    double t = 0;
    int face = -1;
    Vec3 point;
};
std::optional<MeshHit> rayMesh(const Ray3& ray, const KernelMesh& mesh);
// The outline of a mesh face's triangles (each triangle), for highlighting.
std::vector<std::array<Vec3, 3>> meshFaceTriangles(const KernelMesh& mesh, int face);

struct Pick {
    // Face: a face of a solid (the design's own or 3D clean up's); BodyFace:
    // a face of the part the features build.
    // Feature: chosen in the model tree (picking never returns it).
    enum class Kind : std::uint8_t { None, Plane, Sketch, Face, BodyFace, Feature };
    Kind kind = Kind::None;
    PlaneId plane = 0;    // Plane
    SketchId sketch = 0;  // Sketch
    SolidId solid = 0;    // Face
    int face = -1;        // Face; BodyFace: index into the mesh's faces
    FaceTag tag;          // BodyFace
    FeatureId feature = 0;  // Feature
    Vec3 point;           // where it was hit (world)
    double t = 0;         // along the pick ray

    bool operator==(const Pick& o) const {
        return kind == o.kind && plane == o.plane && sketch == o.sketch && solid == o.solid && face == o.face &&
               (kind != Kind::BodyFace || tag == o.tag) && feature == o.feature;
    }
    bool operator!=(const Pick& o) const { return !(*this == o); }
};

struct PickOptions {
    double sketchTolPx = 8.0;   // how near sketch geometry must be on screen
    bool planes = true;
    bool sketches = true;
    bool faces = true;
    SketchId skipSketch = 0;    // e.g. the one being edited
    const KernelMesh* part = nullptr;  // the part the features built, if any
};

// What is under the screen point. Sketch geometry within the tolerance wins
// (it is drawn on top); then the nearest planar face (a solid's round side
// hides what is behind it but isn't picked); then the nearest plane square.
Pick pickAt(const Design& design, const Camera3D& cam, Vec2 screenPx, const PickOptions& opts = {});

// The solid with this id among all the design's solids, or null.
const Solid* findSolid(const std::vector<Solid>& solids, SolidId id);

}  // namespace pensketch
