// 3D clean up: reading a freehand 3D drawing on the page (boxes, extruded
// outlines, cylinders, drawn in isometric or oblique style with visible
// edges only) and making solids from it. Portable.
//
// The page is mm with y down. Each drawn object is read on its own:
//   1. strokes into straight edges (the 2D fitter) and ellipses;
//   2. the object's three axis directions from clusters of edge angles:
//      vertical is Z; with a near-horizontal one the drawing is oblique (X
//      across, Y going back), otherwise isometric-like (X going down to the
//      right, Y up to the right);
//   3. corners joined within joinMm, each edge labelled with its axis;
//   4. corner positions in 3D from the axis edges (least squares), others
//      lifted onto the face they lie in;
//   5. an extrusion: the outline of the visible end face, extruded along
//      the axis with the most edges (boxes, L shapes, wedges); or a
//      cylinder: an ellipse with two parallel side lines.
// Lengths along the axes are taken at full drawn length (isometric drawing,
// cavalier oblique); the cabinet alternative halves the depth of an oblique
// drawing.
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/ellipse.h"
#include "pensketch/fitting.h"
#include "pensketch/solid.h"
#include "pensketch/plane.h"
#include "pensketch/stroke.h"

namespace pensketch {

// The view a drawing was made in: free ink lies on the screen plane, so the
// world X, Y and Z axes, seen through that view, are the page directions its
// edges run along. (Read as a parallel view; a perspective camera is close
// enough over one object.)
struct ViewAxes {
    Plane plane;                       // the ink's plane: facing the viewer, X to the right
    std::array<Vec2, 3> dir;           // page direction (unit, y down) of world +X, +Y, +Z
    std::array<double, 3> k{1, 1, 1};  // drawn mm per true mm along each
    Vec3 toViewer{0, 0, 1};            // world
    // An axis pointing (nearly) at the viewer has no length on the page: its
    // depth can't be read. The worst axis, and whether all three show.
    int shortest = 0;
    double closestAngleDeg = 90;  // the smallest angle between two axes on the page
    bool usable() const { return k[static_cast<std::size_t>(shortest)] >= 0.25 && closestAngleDeg >= 20; }
};
ViewAxes viewAxesFor(const Plane& inkPlane);

struct Interpret3DOptions {
    // When set, edges are read against these axes (the view the ink was drawn
    // in) instead of axes guessed from the drawing, depths come from the view,
    // sizes snap to snapMm, and bodies are placed on the ink's plane where
    // they were drawn (world axes, world position).
    std::optional<ViewAxes> view;
    double snapMm = 0.5;
    double joinMm = 7.0;      // corners this close are one corner
    double axisTolDeg = 15.0; // an edge within this of an axis runs along it
    double minEdgeMm = 3.0;   // shorter strokes are ignored (taps, specks)
    FitOptions fit;           // for the straight edges
};

enum class BodyKind : std::uint8_t { Box, Extrusion, Cylinder };

// How a body was read off the page, to draw it back there and to read it again.
struct PageAxes {
    Vec2 origin2;            // page (mm, y down) of origin3
    Vec3 origin3;            // the 3D point at origin2 (before placing in the world)
    std::array<Vec2, 3> dir; // page direction (unit, y down) of +X, +Y, +Z
    std::array<double, 3> k{1, 1, 1};  // drawn mm per true mm along each axis
    bool oblique = false;
    Vec2 toPage(Vec3 p) const;
    Vec3 viewDir() const;    // towards the viewer
};

struct Body3D {
    BodyKind kind = BodyKind::Box;
    Solid solid;                     // in world mm, placed where it was drawn
    std::vector<StrokeId> strokes;   // the ink it was read from
    PageAxes axes;
    Vec3 worldShift;                 // added to the read 3D points to place it
    // The recovered edges back on the page: those you see, and the hidden ones.
    std::vector<std::array<Vec2, 2>> visible, hidden;
    Vec2 labelAt;                    // where its label goes (page mm)
    int holes = 0;                   // ellipses drawn on it (holes or bosses), not made yet
    // Read against the view's axes (else axes guessed from the drawing).
    bool fromView = false;
    // Boxes and extrusions: the end face outline (world, after placing) and
    // the step from it to the other end.
    std::vector<Vec3> outline;
    Vec3 extrude;
    std::string name() const;        // "box", "extrusion", "cylinder"
};

// What a recognised body becomes as a feature: a closed sketch on a plane and
// an extrude of it. The sketch goes on an end of the body that lies on an
// origin plane (planeId set; a box may be extruded along any of its three
// axes for this, the ground first), else on one that lies on one of `faces`
// (face set), else a new plane: the nearest parallel origin plane offset to
// the body's lower end ("XY offset 15 mm").
struct BodyAsFeature {
    PlaneId planeId = 0;           // an origin plane, or 0: use `plane`
    int face = -1;                 // index into featureFromBody's `faces` when on one
    Plane plane;                   // the sketch plane (world); its name when new
    std::vector<Primitive> geometry;  // sketch mm on it, ids 1, 2, ...
    // A closed sketch, as an accepted Clean up would leave it: the corners
    // joined (coincident), lines along the sketch's axes horizontal or
    // vertical (else square corners perpendicular), and its sizes dimensioned.
    std::vector<Constraint> constraints;
    double depth = 0;              // mm
    bool flipped = false;          // extrude against the plane's normal
};
std::optional<BodyAsFeature> featureFromBody(const Body3D& b, double tolMm = 0.01,
                                            const std::vector<Plane>& faces = {});

// The constraints that make a drawn outline (lines and arcs end to end, or a
// circle) a closed, fully joined sketch: coincident ends (ends within joinMm
// are first moved together), H / V for lines within 0.5 degrees of the
// sketch's axes, perpendicular for other square corners, and, when
// `dimension`, lengths (all but one horizontal and one vertical line of a
// square-cornered outline, which closing the shape sets) and radii. Zero ids
// in `geometry` are numbered from 1 past the largest; constraint ids from
// firstConstraintId. Constraints already in `existing` are not repeated.
std::vector<Constraint> outlineConstraints(std::vector<Primitive>& geometry, bool dimension = true,
                                           double joinMm = 1e-3, ConstraintId firstConstraintId = 1,
                                           const std::vector<Constraint>& existing = {});

// Moves a body read against a view along the view direction, so its lowest
// face rests on what is under it: `hit` gives the distance along a ray to the
// nearest surface (a face of the part, a solid, a plane), if any. Then snaps
// its position to snapMm. False (unmoved) if nothing is under it.
bool restBody(Body3D& b, const ViewAxes& view, const std::function<std::optional<double>(const Ray3&)>& hit,
              double snapMm = 0.5);

// Reads the strokes; one body per object recognised. `cabinet`: read oblique
// depths at half length.
// A solid's edges in world space, for showing a proposed solid as a true 3D
// wireframe: polyhedron edges; a cylinder's two end circles and its two
// outline lines (square to the view). Each edge is marked seen or hidden
// from the direction `toViewer`; the points don't depend on the view
// except the cylinder's outline lines and where its circles change from
// seen to hidden.
struct WireEdge {
    std::vector<Vec3> pts;
    bool visible = true;
};
std::vector<WireEdge> wireframe(const Solid& s, Vec3 toViewer, int segments = 48);

// The ink a body was read from, lifted into 3D onto the body: each point
// goes to the nearest of the body's edges as seen in the view it was drawn
// in (within tolMm on the page), at the point of that edge on the point's
// line of sight; a point near no edge (a stray mark) goes to the body's
// depth on its line of sight. One polyline per stroke, in `strokes` order
// (empty for strokes the body didn't use).
std::vector<std::vector<Vec3>> liftInk(const Body3D& b, const std::vector<Stroke>& strokes, const ViewAxes& view,
                                       double tolMm = 4.0);

// `note`, if given, says how the drawing was read (against the view, or why not).
std::vector<Body3D> interpret3D(const std::vector<Stroke>& strokes, const Interpret3DOptions& opts = {},
                                bool cabinet = false, std::string* note = nullptr);

// The same body read with half depth (oblique drawings only): its solid and
// page edges again. Nothing if it isn't oblique.
std::optional<Body3D> cabinetVersion(const std::vector<Stroke>& strokes, const Body3D& b,
                                     const Interpret3DOptions& opts = {});

}  // namespace pensketch
