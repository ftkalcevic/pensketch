// Cubic B-splines for freeform curves: open (clamped, so the curve starts at
// the first control point and ends at the last) or closed (periodic). Knots
// are uniform. Evaluation, and a least-squares fit to ink with the fewest
// control points that meet a tolerance, a little smoothing so hand wobble is
// not followed, and optional pinned ends and end directions (to meet
// neighbouring pieces exactly, or tangentially).
#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "pensketch/geometry.h"

namespace pensketch {

constexpr int kSplineDegree = 3;

// The knot vector, normalised to [0, 1]: clamped uniform for an open spline
// with n control points (n + 4 knots), uniform for a closed one (the curve
// wraps; n + 7 knots covering the n spans plus the wrap).
std::vector<double> splineKnots(std::size_t n, bool closed);

// Which control points (indices) carry what weight at parameter t in [0, 1].
void splineBasis(std::size_t n, bool closed, double t, std::size_t idx[4], double w[4]);

Vec2 splinePoint(const std::vector<Vec2>& ctrl, bool closed, double t);

struct SplineFitOptions {
    bool closed = false;
    double tolMm = 0.35;     // rms distance from the points to aim for
    int minCtrl = 4;
    int maxCtrl = 12;
    double smooth = 0.0005;  // weight of the bending penalty on the control polygon
    std::optional<Vec2> start, end;          // open: pin the ends here
    std::optional<Vec2> startDir, endDir;    // open: travel direction at the ends (needs the pin)
    int passes = 3;          // fit, then re-place each point's parameter, this many times
    std::vector<double> params;  // optional starting parameter (0..1) for each point; else chord length
};

struct SplineFit {
    std::vector<Vec2> ctrl;
    double rms = 0;
    double maxErr = 0;
};

// `pts` in order along the curve (for a closed curve, once round).
SplineFit fitSpline(const std::vector<Vec2>& pts, const SplineFitOptions& opts);

}  // namespace pensketch
