// Fitting ellipses to ink: a circle drawn in a 3D sketch is an ellipse on
// the page (the end of a cylinder, a hole in a face). Direct least squares
// (Fitzgibbon, in the numerically stable form of Halir and Flusser), which
// always gives an ellipse. Portable.
#pragma once

#include <optional>
#include <vector>

#include "pensketch/geometry.h"

namespace pensketch {

struct Ellipse2 {
    Vec2 centre;
    double a = 0;      // semi-major
    double b = 0;      // semi-minor
    double angle = 0;  // of the major axis, radians
    Vec2 pointAt(double t) const;          // t: the parameter angle
    double parameterOf(Vec2 p) const;      // the parameter angle of (the point nearest) p
    Vec2 majorDir() const;
    Vec2 minorDir() const;
    double distanceTo(Vec2 p) const;       // approximate (sampled), mm
};

struct EllipseFit {
    Ellipse2 e;
    double rms = 0;         // distance of the points from it, mm
    double maxDev = 0;
    double sweep = 0;       // how much of it the points go round, radians (2 pi: all of it)
    double tStart = 0;      // parameter angles of the first and last points
    double tEnd = 0;        // (the points run from tStart by `sweep`, either way round)
    bool closed = false;    // goes (nearly) all the way round
};

// Nothing for fewer than 6 points, or points on a line.
std::optional<EllipseFit> fitEllipse(const std::vector<Vec2>& points);

}  // namespace pensketch
