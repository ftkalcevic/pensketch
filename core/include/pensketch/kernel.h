// The geometry kernel interface: what the 3D features ask of a solid modeller.
// Platform-free and kernel-free: OpenCASCADE sits behind it in
// kernel/kernel_occt.cpp (built when PENSKETCH_WITH_OCCT finds OCCT), so the
// core and its tests never see OCCT headers. Without OCCT a simple kernel
// (core/src/simple_kernel.cpp) makes plain extrusions, without booleans.
//
// The kernel holds one part. Features are applied in order; each one adds
// (Extrude: fused) or takes away (Cut) material. A feature that fails leaves
// the part as it was. The result comes back as triangles, edge polylines and
// faces, each face tagged with the feature and role that made it.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "pensketch/feature.h"
#include "pensketch/math3d.h"
#include "pensketch/plane.h"
#include "pensketch/primitive.h"

namespace pensketch {

// ---- What goes in ----

struct KernelPiece {
    Primitive prim;          // sketch mm on the feature's plane, running into the next piece
    PrimitiveId source = 0;  // the sketch geometry (for side face tags)
};
struct KernelLoop {
    std::vector<KernelPiece> pieces;
};
struct KernelRegion {
    KernelLoop outer;
    std::vector<KernelLoop> holes;
    double area = 0;  // mm^2
};

struct FeatureInput {
    FeatureId id = 0;
    FeatureKind kind = FeatureKind::Extrude;
    Plane plane;                       // the sketch's plane (sketch mm -> world)
    std::vector<KernelRegion> regions;
    Vec3 direction{0, 0, 1};           // unit, world
    double start = 0, end = 10;        // along direction from the plane (mm), start < end
    bool throughAll = false;           // cuts: from start right through the part
};

struct FeatureResult {
    FeatureId id = 0;
    bool ok = true;
    std::string message;  // why it failed
};

// ---- What comes out ----

struct KernelFace {
    FaceTag tag;
    bool planar = false;
    Plane plane;  // planar faces: on the face, normal outward, X level where it can be
};

struct KernelMesh {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;          // per position, outward
    std::vector<std::uint32_t> indices; // triangles, counter-clockwise seen from outside
    std::vector<int> triangleFace;      // per triangle: index into faces
    std::vector<KernelFace> faces;
    std::vector<std::vector<Vec3>> edges;  // polylines along the part's edges
    double volume = 0;                  // mm^3
    bool empty() const { return indices.empty(); }
    Box3 bounds() const;
};

class GeometryKernel {
public:
    virtual ~GeometryKernel() = default;
    virtual std::string name() const = 0;  // e.g. "OpenCASCADE 8.0.1"
    virtual bool booleans() const = 0;     // can cut and join (the simple kernel can't)
    virtual void reset() = 0;              // an empty part
    virtual FeatureResult apply(const FeatureInput& f) = 0;
    virtual std::vector<KernelFace> faces() const = 0;  // the part's faces now (no triangles)
    virtual KernelMesh mesh(double deflectionMm = 0.05) const = 0;
};

// The kernel this build has: OpenCASCADE, or the simple one.
std::unique_ptr<GeometryKernel> makeGeometryKernel();
// Always there: plain extrusions as separate pieces (no cut, no join).
std::unique_ptr<GeometryKernel> makeSimpleKernel();

// A level X axis for a plane with this normal (square to Z where it can be),
// so the camera can look straight at it with X to the right.
Vec3 levelXAxis(Vec3 normal);

}  // namespace pensketch
