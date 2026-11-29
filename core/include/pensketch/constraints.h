// Geometric constraints between primitives: finding likely ones in a rough
// sketch, and adjusting the geometry so accepted ones hold exactly.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "pensketch/primitive.h"

namespace pensketch {

enum class ConstraintType : std::uint8_t {
    Coincident,     // point r1 of p1 on point r2 of p2
    Horizontal,     // line p1
    Vertical,       // line p1
    Parallel,       // lines p1, p2
    Perpendicular,  // lines p1, p2
    Tangent,        // p1, p2 meet smoothly at points r1, r2 (or line touches circle)
    Concentric,     // arcs/circles p1, p2 share a centre
    EqualLength,    // lines p1, p2
    EqualRadius,    // arcs/circles p1, p2
};

using ConstraintId = std::uint64_t;

struct Constraint {
    ConstraintId id = 0;
    ConstraintType type = ConstraintType::Coincident;
    PrimitiveId p1 = 0;
    PrimitiveId p2 = 0;  // 0 for single-primitive constraints
    PointRef r1 = PointRef::Start;
    PointRef r2 = PointRef::Start;

    bool operator==(const Constraint& o) const {
        return id == o.id && type == o.type && p1 == o.p1 && p2 == o.p2 && r1 == o.r1 && r2 == o.r2;
    }
    bool involves(PrimitiveId p) const { return p1 == p || (p2 != 0 && p2 == p); }
};

const char* constraintName(ConstraintType t);          // "horizontal", ... (file format)
bool constraintFromName(const std::string& s, ConstraintType& out);
const char* constraintSymbol(ConstraintType t);        // short label for the screen (UTF-8)

// True when two constraints say the same thing (ignores id; pairs in either order).
bool sameConstraint(const Constraint& a, const Constraint& b);

struct InferOptions {
    double jitterMm = 0.35;        // as in FitOptions
    // Hand-drawn lines are rarely within a few degrees of square, so these
    // are generous. Accepting a suggestion makes it exact.
    double axisTolDeg = 12.0;      // horizontal, vertical
    double angleTolDeg = 12.0;     // perpendicular (lines that meet), parallel (same shape)
    double tangentTolDeg = 10.0;
    double equalFraction = 0.06;   // equal length / radius, relative difference
    double concentricFraction = 0.08;  // centre gap relative to the smaller radius
};

// Suggests constraints that nearly hold. Each suggestion involves at least
// one primitive in `focus` (all primitives when focus is empty) and does not
// repeat one in `existing`. Pairs (parallel, equal, concentric) are only
// suggested within one shape: primitives linked by coincident constraints. Suggestions are ordered: coincident, horizontal,
// vertical, perpendicular, parallel, tangent, concentric, equal.
std::vector<Constraint> inferConstraints(const std::vector<Primitive>& geometry,
                                         const std::vector<Constraint>& existing,
                                         const std::vector<PrimitiveId>& focus,
                                         const InferOptions& opts = {});

// How far a constraint is from holding, in mm (angles scaled by line length).
double constraintError(const std::vector<Primitive>& geometry, const Constraint& c);

// Holds a point (or a radius) where a drag put it while the solver makes the
// rest of the shape fit around it. Treated like a constraint.
struct SolvePin {
    PrimitiveId id = 0;
    PointRef ref = PointRef::Start;
    Vec2 pos;
    bool isRadius = false;  // pin the radius instead of a point
    int ctrlIndex = -1;     // spline: pin this control point instead
    double radius = 0;
};

struct SolveOptions {
    int maxIterations = 60;
    double tolerance = 1e-5;   // mm; all constraints within this = converged
    double stayWeight = 1e-3;  // pull towards the original geometry (keeps moves small)
    std::vector<SolvePin> pins;  // only act on primitives some constraint touches
};

struct SolveResult {
    bool converged = false;
    double maxError = 0;  // largest constraint error after solving, mm
    int iterations = 0;
};

// Moves the geometry the least it can so all constraints hold. Primitives not
// touched by any constraint are left exactly as they were. On failure (for
// example conflicting constraints) the geometry is the best compromise found.
SolveResult solveConstraints(std::vector<Primitive>& geometry, const std::vector<Constraint>& constraints,
                             const SolveOptions& opts = {});

// A screen anchor for a constraint's label, in document mm.
Vec2 constraintAnchor(const std::vector<Primitive>& geometry, const Constraint& c);

}  // namespace pensketch
