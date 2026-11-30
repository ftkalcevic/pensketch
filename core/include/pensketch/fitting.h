// Turning ink into geometry: fits one stroke to a chain of lines and arcs,
// or a single circle. Pure functions; nothing here touches the document.
#pragma once

#include <cstddef>
#include <vector>

#include "pensketch/primitive.h"
#include "pensketch/stroke.h"

namespace pensketch {

struct FitOptions {
    // Typical hand wobble in document mm. The app divides this by the zoom
    // so tolerances follow what you see on screen. It is a floor: the
    // allowances below grow with the size of what is drawn.
    double jitterMm = 0.35;
    double cornerAngleDeg = 35.0;  // sharper turns than this are corners
    double closeGapFraction = 0.12;  // end-to-start gap, as a fraction of size, that counts as closed
    // A run is one line when its points stray from the best line by no more
    // than these fractions of its length (rms and worst point). Hand-drawn
    // lines bow by several percent.
    double lineRmsFraction = 0.045;
    double lineMaxFraction = 0.12;
    double lineEndTurnDeg = 40.0;  // a line's first and last fifth may not turn away more than this
    // An arc must turn at least this far (flatter curves are lines) and fit
    // within these fractions of its radius.
    double minArcSweepDeg = 45.0;
    double arcRmsFraction = 0.035;
    double arcMaxFraction = 0.1;
    // A closed loop with no sharp turn is a circle if a circle fits within
    // this fraction of its radius (rms). Drawn circles are lopsided.
    double circleRmsFraction = 0.25;
    double sharpTurnDeg = 55.0;    // a turn this sharp over a short stretch rules out a circle
    // Pieces between two lines shorter than this fraction of the stroke's size
    // (and under 35% of the shorter line) are scraps of a messy corner.
    double scrapFraction = 0.15;
    // The longest flick or hook (as the pen lands or lifts, or overshoots a
    // corner) that is dropped rather than fitted, in document mm. Anything
    // longer is ink you meant and is always fitted. The relative allowances
    // (a fraction of the run next to it) are capped by this.
    double maxHookMm = 6.0;
};

struct LineFit {
    Vec2 a, b;        // the input's first and last points projected onto the line
    double rms = 0;   // root-mean-square distance of the points from the line
    double maxErr = 0;
};

struct CircleFit {
    bool ok = false;
    Vec2 centre;
    double radius = 0;
    double rms = 0;
    double maxErr = 0;
};

// Best-fit line (total least squares). Needs at least 2 points.
LineFit fitLine(const std::vector<Vec2>& pts);

// Best-fit circle: algebraic (Kasa) start, refined geometrically. Needs 3+
// points that are not all on a line.
CircleFit fitCircle(const std::vector<Vec2>& pts);

// Points spaced `spacing` apart along the path (keeps first and last).
std::vector<Vec2> resample(const std::vector<Vec2>& pts, double spacing);

// Total path length.
double pathLength(const std::vector<Vec2>& pts);

// Indices of corners in an evenly resampled path (ShortStraw with an angle
// check). Always includes 0 and the last index.
std::vector<std::size_t> findCorners(const std::vector<Vec2>& resampled, double cornerAngleDeg);

struct StrokeFit {
    std::vector<Primitive> primitives;  // in drawing order, ids left at 0
    bool closed = false;                // the chain's end meets its start
};

// Fits a stroke. Consecutive primitives share their end points exactly.
// A dot or a tiny scribble gives no primitives.
StrokeFit fitStroke(const Stroke& stroke, const FitOptions& opts = {});

}  // namespace pensketch
