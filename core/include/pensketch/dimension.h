// Dimensions: a line's length and an arc's or circle's radius, as driving
// constraints (the solver makes the geometry fit the value) or driven ones
// (reference only, shown in brackets). This file is how they look and are
// picked; the value itself is a Constraint (Distance or Radius).
//
//   length:   |<----- 10 mm ----->|      (extension lines, arrows out to them)
//   radius:   . ---- R10 mm ---->)       (from the centre to the arc)
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/primitive.h"

namespace pensketch {

bool isDimension(ConstraintType t);
// The dimension kind a piece takes: Distance for a line, Radius for an arc
// or circle, nothing for a spline.
std::optional<ConstraintType> dimensionKindFor(const Primitive& p);

// What the piece measures now (length or radius).
double measuredValue(const Primitive& p, ConstraintType kind);
// What a dimension measures now (any kind; 0 if its pieces are gone).
double measuredDimension(const Constraint& c, const std::vector<Primitive>& geometry);

// The dimension two pieces take: lines nearly parallel (within 5 degrees)
// are a distance apart, other lines an angle; a line and an arc or circle,
// or two arcs or circles, a distance (to the centres). Nothing for splines.
std::optional<ConstraintType> pairDimensionKind(const Primitive& a, const Primitive& b);
// The same for what was picked: a piece (Whole) or one of its points (an end,
// a line's middle as Centre, a centre). Two points give a distance; a point
// and a line the distance across; two lines as above.
std::optional<ConstraintType> pairDimensionKind(const Primitive& a, PointRef ra, const Primitive& b, PointRef rb);
// An arc or circle picked whole counts by its centre.
PointRef normalisePick(const Primitive& p, PointRef r);
// Between two points: horizontal if they're nearly level, vertical if
// nearly upright, else straight (0).
std::uint8_t defaultAxis(Vec2 pa, Vec2 pb);

// "10 mm", "12.5 mm", "R10 mm"; a driven one in brackets, "(10 mm)", showing
// what the geometry measures.
std::string dimensionText(const Constraint& c, const std::vector<Primitive>& geometry);
std::string formatMm(double v);  // "10", "12.5", "0.25"

// A typed or written value: "10", "10mm", "12,5 mm", "R6", "Ø10" (a diameter:
// halved for a radius when `isRadius`). Nothing if it isn't a positive number.
std::optional<double> parseDimensionValue(const std::string& text, bool isRadius);

// A sensible starting value: the measured size to 0.1 mm.
double roundDimension(double v);

// Where a new dimension sits: a line's on the side away from the rest of
// its shape (`shapeCentre`), `gapMm` off; a radius towards the arc's middle.
Vec2 defaultDimensionOffset(const Primitive& p, ConstraintType kind, Vec2 shapeCentre, double gapMm);
// Where a new two-piece dimension sits.
Vec2 defaultPairOffset(const Constraint& c, const std::vector<Primitive>& geometry, double gapMm);

// The drawing of a dimension, in document mm.
struct DimensionLayout {
    std::vector<std::array<Vec2, 2>> lines;   // extension and dimension lines, leaders
    std::vector<std::array<Vec2, 3>> arrows;  // filled arrowheads (tip first)
    std::vector<Vec2> dots;                   // the centre of a radius
    Vec2 textCentre;                          // horizontal text, centred here (never upside down)
    double textWidth = 0, textHeight = 0;
    std::string text;
    bool ok = false;
};
// textMm: the text height (the app sizes it from millimetres on the glass).
DimensionLayout layoutDimension(const Constraint& c, const std::vector<Primitive>& geometry, double textMm);

// The dimension whose text box (grown by slop) contains p.
std::optional<ConstraintId> hitDimension(const std::vector<Constraint>& constraints,
                                         const std::vector<Primitive>& geometry, Vec2 p, double textMm, double slop);

// Dragging a dimension: a length's line slides in and out (its offset
// follows p); a radius's leader turns about the centre to point at p.
void moveDimension(Constraint& c, const std::vector<Primitive>& geometry, Vec2 p);

}  // namespace pensketch
