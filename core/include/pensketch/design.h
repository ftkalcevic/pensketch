// The whole design in the 3D workspace: planes, the sketches on them (in
// order), solids, the camera, and which sketch is being edited. Portable.
//
// Each sketch keeps the 2D sketch data exactly as the 2D tools know it (a
// Document: ink, geometry, constraints, dimensions, text), in sketch mm on
// its plane (see plane.h). Solids that 3D clean up read from a sketch's ink
// stay in that sketch's Document with the strokes they came from; solids of
// the design itself (not read from any sketch) are in designContent().
#pragma once

#include <cstdint>
#include <list>
#include <optional>
#include <string>
#include <vector>

#include "pensketch/camera3d.h"
#include "pensketch/document.h"
#include "pensketch/feature.h"
#include "pensketch/plane.h"
#include "pensketch/solid.h"

namespace pensketch {

struct Sketch {
    SketchId id = 0;
    std::string name;
    PlaneId plane = kPlaneXY;
    // Free ink drawn on the 3D view (on the screen plane at the time), as
    // opposed to a sketch made on purpose on a plane or face.
    bool freeInk = false;
    Document content;
};

// Free ink lifted into 3D by 3D clean up and kept with the feature it made:
// the strokes (of a free ink sketch) and their 3D polylines.
struct Ink3D {
    FeatureId feature = 0;
    SketchId sketch = 0;
    std::vector<StrokeId> strokeIds;
    std::vector<std::vector<Vec3>> strokes;
    bool operator==(const Ink3D& o) const {
        return feature == o.feature && sketch == o.sketch && strokeIds == o.strokeIds && strokes == o.strokes;
    }
};

class Design {
public:
    Design();  // the origin planes, nothing else

    // ---- Planes ----
    const std::vector<Plane>& planes() const { return planes_; }
    const Plane* findPlane(PlaneId id) const;
    // Adds a plane; a zero id gets a fresh one. Returns its id.
    PlaneId addPlane(Plane p);

    // ---- Sketches (in order; references stay valid while a sketch exists) ----
    std::list<Sketch>& sketches() { return sketches_; }
    const std::list<Sketch>& sketches() const { return sketches_; }
    Sketch* findSketch(SketchId id);
    const Sketch* findSketch(SketchId id) const;
    // Adds an empty sketch on a plane; an empty name becomes "Sketch N" (or
    // "Free ink N"). Returns it.
    Sketch& addSketch(PlaneId plane, std::string name = {}, bool freeInk = false);
    // Adds a sketch as it is (loading); a zero or repeated id gets a fresh one.
    Sketch& addSketch(Sketch s);
    bool removeSketch(SketchId id);
    // The plane a sketch is on (the XY plane if its plane is missing).
    const Plane& planeOf(const Sketch& s) const;

    // ---- Solids ----
    // The design's own content: today only solids (not from a sketch).
    Document& designContent() { return root_; }
    const Document& designContent() const { return root_; }
    // Every solid: the design's own, then each sketch's in order.
    std::vector<Solid> allSolids() const;

    // ---- Features (built in order into the part; see regenerate.h) ----
    const std::vector<Feature>& features() const { return features_; }
    void setFeatures(std::vector<Feature> f);
    const Feature* findFeature(FeatureId id) const;
    FeatureId newFeatureId() const;  // one more than the largest
    // The features that use a sketch.
    std::vector<FeatureId> featuresUsing(SketchId sketch) const;
    // Moves a plane (one on a face, after a rebuild). True if it changed.
    bool updatePlane(const Plane& p);

    // ---- 3D ink (shown faded in 3D, in place of its flat strokes, while its feature exists) ----
    std::vector<Ink3D> ink3d;

    // ---- View ----
    Camera3D camera;
    bool cameraSaved = false;   // loaded from a file that had a camera (version 8)
    SketchId activeSketch = 0;  // the sketch being edited (0: none)

    // Bounds of everything in world mm: solids and sketch content.
    Box3 bounds() const;
    // Half the side of the squares the planes are drawn and picked as.
    double planeDisplayHalfSize() const;

    // Incremented on changes made through Design (planes, sketches added or
    // removed); sketch contents count their own revisions.
    std::uint64_t revision() const { return revision_; }
    // A number that changes whenever anything in the design changes,
    // including any sketch's content (for redrawing caches).
    std::uint64_t contentRevision() const;
    void touch() { ++revision_; }

private:
    std::vector<Plane> planes_;
    std::list<Sketch> sketches_;
    std::vector<Feature> features_;
    Document root_;
    PlaneId nextPlaneId_ = kFirstUserPlane;
    SketchId nextSketchId_ = 1;
    std::uint64_t revision_ = 0;
};

// ---- Sketch geometry in world space (for the platform layer and picking) ----

struct WorldPolyline {
    std::vector<Vec3> points;
    bool construction = false;
    bool ink = false;          // a stroke not yet fitted, rather than geometry
    PrimitiveId primitive = 0; // the geometry it came from (0 for ink)
};
// The sketch's geometry (lines, arcs, circles, splines; segments no longer
// than maxSegmentMm) and, if withInk, the centre lines of strokes that have
// no geometry, in world mm.
std::vector<WorldPolyline> sketchGeometryInWorld(const Sketch& sketch, const Plane& plane, double maxSegmentMm = 2.0,
                                                 bool withInk = true);

}  // namespace pensketch
