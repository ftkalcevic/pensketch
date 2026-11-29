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
#include <optional>
#include <string>
#include <vector>

#include "pensketch/ellipse.h"
#include "pensketch/fitting.h"
#include "pensketch/solid.h"
#include "pensketch/stroke.h"

namespace pensketch {

struct Interpret3DOptions {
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
    std::string name() const;        // "box", "extrusion", "cylinder"
};

// Reads the strokes; one body per object recognised. `cabinet`: read oblique
// depths at half length.
std::vector<Body3D> interpret3D(const std::vector<Stroke>& strokes, const Interpret3DOptions& opts = {},
                                bool cabinet = false);

// The same body read with half depth (oblique drawings only): its solid and
// page edges again. Nothing if it isn't oblique.
std::optional<Body3D> cabinetVersion(const std::vector<Stroke>& strokes, const Body3D& b,
                                     const Interpret3DOptions& opts = {});

}  // namespace pensketch
