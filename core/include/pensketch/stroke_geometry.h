// Turns stroke points into drawable shapes: smoothing, and the outline of a
// variable-width ribbon. Renderer-neutral: produces polygons in document units.
#pragma once

#include <vector>

#include "pensketch/pressure.h"
#include "pensketch/stroke.h"

namespace pensketch {

// Catmull-Rom spline through the points, resampled so consecutive output
// points are roughly maxSpacingMm apart (each segment is split by its chord
// length, so tight curves can exceed it slightly). Pressure, tilt and time are
// interpolated linearly. Passes every input point; first and last are kept.
std::vector<StrokePoint> smoothCatmullRom(const std::vector<StrokePoint>& points,
                                          double maxSpacingMm);

// Drops points closer than minSpacingMm to the previously kept point (always
// keeps the first and last). Cuts jitter from a pen held still.
std::vector<StrokePoint> decimate(const std::vector<StrokePoint>& points, double minSpacingMm);

// Half-width of the stroke at a point, in mm.
inline double halfWidthAt(const StrokePoint& p, const StrokeStyle& style,
                          const PressureCurve& curve) {
    return 0.5 * style.widthMm * curve.widthFactor(p.pressure);
}

struct OutlineOptions {
    double maxSpacingMm = 0.25;  // smoothing resolution
    int capSegments = 8;         // segments per round end cap (half circle)
};

// Closed outline of the stroke as a ribbon with round caps. Fill it with the
// non-zero winding rule. A single point (or all points equal) gives a circle.
// Empty input gives an empty polygon.
std::vector<Vec2> strokeOutline(const Stroke& stroke, const PressureCurve& curve,
                                const OutlineOptions& opts = {});

// A circle approximated by a polygon (used for dots and the eraser cursor).
std::vector<Vec2> circlePolygon(Vec2 centre, double radius, int segments = 24);

}  // namespace pensketch
