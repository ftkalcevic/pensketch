#include <algorithm>
#include <cmath>

#include "pensketch/constraints.h"
#include "testing.h"

using namespace pensketch;

namespace {
Primitive withId(Primitive p, PrimitiveId id) {
    p.id = id;
    return p;
}
bool hasSuggestion(const std::vector<Constraint>& v, ConstraintType t, PrimitiveId p1, PrimitiveId p2 = 0) {
    for (const auto& c : v)
        if (c.type == t && ((c.p1 == p1 && c.p2 == p2) || (c.p1 == p2 && c.p2 == p1))) return true;
    return false;
}
Constraint make(ConstraintType t, PrimitiveId p1, PrimitiveId p2 = 0, PointRef r1 = PointRef::Start,
                PointRef r2 = PointRef::Start) {
    Constraint c;
    c.type = t;
    c.p1 = p1;
    c.p2 = p2;
    c.r1 = r1;
    c.r2 = r2;
    return c;
}
}  // namespace

TEST(Constraints, NamesRoundTrip) {
    for (ConstraintType t : {ConstraintType::Coincident, ConstraintType::Horizontal, ConstraintType::Vertical,
                             ConstraintType::Parallel, ConstraintType::Perpendicular, ConstraintType::Tangent,
                             ConstraintType::Concentric, ConstraintType::EqualLength, ConstraintType::EqualRadius}) {
        ConstraintType back;
        CHECK(constraintFromName(constraintName(t), back));
        CHECK(back == t);
        CHECK(std::string(constraintSymbol(t)).size() > 0);
    }
    ConstraintType x;
    CHECK(!constraintFromName("sideways", x));
}

TEST(Constraints, SameConstraintIgnoresOrder) {
    const Constraint a = make(ConstraintType::Parallel, 1, 2);
    const Constraint b = make(ConstraintType::Parallel, 2, 1);
    CHECK(sameConstraint(a, b));
    CHECK(!sameConstraint(a, make(ConstraintType::Perpendicular, 1, 2)));
}

TEST(Constraints, InfersHorizontalAndVertical) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 1}), 1),
                             withId(Primitive::line({50, 0}, {51.5, 30}), 2),
                             withId(Primitive::line({0, 50}, {30, 70}), 3)};
    const auto s = inferConstraints(g, {}, {});
    CHECK(hasSuggestion(s, ConstraintType::Horizontal, 1));
    CHECK(hasSuggestion(s, ConstraintType::Vertical, 2));
    CHECK(!hasSuggestion(s, ConstraintType::Horizontal, 3));
    CHECK(!hasSuggestion(s, ConstraintType::Vertical, 3));
}

TEST(Constraints, InfersPerpendicularOnlyForMeetingLines) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {20, 10}), 1),
                             withId(Primitive::line({20, 10}, {15, 20}), 2),   // meets 1, perpendicular
                             withId(Primitive::line({60, 60}, {55, 70}), 3)};  // perpendicular to 1 but apart
    const auto s = inferConstraints(g, {}, {});
    CHECK(hasSuggestion(s, ConstraintType::Perpendicular, 1, 2));
    CHECK(!hasSuggestion(s, ConstraintType::Perpendicular, 1, 3));
    // 2 and 3 are parallel but belong to different shapes.
    CHECK(!hasSuggestion(s, ConstraintType::Parallel, 2, 3));
}

TEST(Constraints, ParallelWithinOneShape) {
    // Two slanted sides of one shape (linked through a third line), 8 degrees off parallel.
    const double a2 = 60.0 * kPi / 180.0, a3 = 68.0 * kPi / 180.0;
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 0}), 1),
                             withId(Primitive::line({30, 0}, {30 + 20 * std::cos(a2), 20 * std::sin(a2)}), 2),
                             withId(Primitive::line({20 * std::cos(a3), 20 * std::sin(a3)}, {0, 0}), 3)};
    std::vector<Constraint> joins{make(ConstraintType::Coincident, 1, 2, PointRef::End, PointRef::Start),
                                  make(ConstraintType::Coincident, 3, 1, PointRef::End, PointRef::Start)};
    const auto s = inferConstraints(g, joins, {});
    CHECK(hasSuggestion(s, ConstraintType::Parallel, 2, 3));
}

TEST(Constraints, GenerousHorizontalAndVertical) {
    // Hand-drawn sides are often 5 to 10 degrees off square.
    const double a = 9.0 * kPi / 180.0;
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {40 * std::cos(a), 40 * std::sin(a)}), 1),
                             withId(Primitive::line({0, 0}, {30 * std::sin(a), 30 * std::cos(a)}), 2),
                             withId(Primitive::line({0, 0}, {30, 30 * std::tan(20 * kPi / 180)}), 3)};
    const auto s = inferConstraints(g, {}, {});
    CHECK(hasSuggestion(s, ConstraintType::Horizontal, 1));
    CHECK(hasSuggestion(s, ConstraintType::Vertical, 2));
    CHECK(!hasSuggestion(s, ConstraintType::Horizontal, 3));
}

TEST(Constraints, NoParallelBetweenTwoHorizontals) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 0.5}), 1),
                             withId(Primitive::line({0, 10}, {30, 10.5}), 2)};
    const auto s = inferConstraints(g, {}, {});
    CHECK(hasSuggestion(s, ConstraintType::Horizontal, 1));
    CHECK(hasSuggestion(s, ConstraintType::Horizontal, 2));
    CHECK(!hasSuggestion(s, ConstraintType::Parallel, 1, 2));
}

TEST(Constraints, InfersCoincidentEnds) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {20, 0}), 1),
                             withId(Primitive::line({20.5, 0.4}, {20, 20}), 2)};
    const auto s = inferConstraints(g, {}, {});
    bool found = false;
    for (const auto& c : s)
        if (c.type == ConstraintType::Coincident && c.r1 == PointRef::End && c.r2 == PointRef::Start) found = true;
    CHECK(found);
}

TEST(Constraints, InfersConcentricAndEqualRadius) {
    std::vector<Primitive> g{withId(Primitive::circle({0, 0}, 10), 1), withId(Primitive::circle({0.3, -0.2}, 20), 2),
                             withId(Primitive::circle({50, 0}, 10.3), 3)};
    const auto s = inferConstraints(g, {}, {});
    CHECK(hasSuggestion(s, ConstraintType::Concentric, 1, 2));
    CHECK(!hasSuggestion(s, ConstraintType::Concentric, 1, 3));
    // Separate circles of about the same size: not suggested (a row of
    // circles would otherwise give a suggestion for every pair).
    CHECK(!hasSuggestion(s, ConstraintType::EqualRadius, 1, 3));
    CHECK(!hasSuggestion(s, ConstraintType::EqualRadius, 1, 2));
}

TEST(Constraints, EqualRadiusWithinOneShape) {
    // The two round ends of a slot.
    const Primitive a1 = Primitive::arcThrough({40, 0}, {50, 10}, {40, 20});
    const Primitive a2 = Primitive::arcThrough({0, 20}, {-10.3, 10}, {0, 0});
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {40, 0}), 1), withId(a1, 2),
                             withId(Primitive::line({40, 20}, {0, 20}), 3), withId(a2, 4)};
    std::vector<Constraint> joins{make(ConstraintType::Coincident, 1, 2, PointRef::End, PointRef::Start),
                                  make(ConstraintType::Coincident, 2, 3, PointRef::End, PointRef::Start),
                                  make(ConstraintType::Coincident, 3, 4, PointRef::End, PointRef::Start)};
    const auto s = inferConstraints(g, joins, {});
    CHECK(hasSuggestion(s, ConstraintType::EqualRadius, 2, 4));
}

TEST(Constraints, InfersTangentLineArc) {
    // Line along y=0 to (20,0), then a quarter arc about (20,10) heading up.
    const Primitive arc = Primitive::arcThrough({20, 0}, {20 + 10 * std::sqrt(0.5), 10 - 10 * std::sqrt(0.5)}, {30, 10});
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {20, 0}), 1), withId(arc, 2)};
    const auto s = inferConstraints(g, {}, {});
    CHECK(hasSuggestion(s, ConstraintType::Tangent, 1, 2));
}

TEST(Constraints, InfersEqualLengthOncePerPair) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 10}), 1),
                             withId(Primitive::line({30, 10}, {40.5, 40}), 2)};  // ~31.6 vs ~31.8, joined
    const auto s = inferConstraints(g, {make(ConstraintType::Coincident, 1, 2, PointRef::End, PointRef::Start)}, {});
    int n = 0;
    for (const auto& c : s) n += c.type == ConstraintType::EqualLength;
    CHECK_EQ(n, 1);
}

TEST(Constraints, FocusAndExistingFilter) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 0.5}), 1),
                             withId(Primitive::line({0, 10}, {0.5, 40}), 2)};
    auto s = inferConstraints(g, {}, {2});
    CHECK(!hasSuggestion(s, ConstraintType::Horizontal, 1));
    CHECK(hasSuggestion(s, ConstraintType::Vertical, 2));
    s = inferConstraints(g, {make(ConstraintType::Vertical, 2)}, {2});
    CHECK(!hasSuggestion(s, ConstraintType::Vertical, 2));
}

TEST(Constraints, ErrorMeasures) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {10, 2}), 1)};
    CHECK_NEAR(constraintError(g, make(ConstraintType::Horizontal, 1)), 2, 1e-12);
    CHECK_NEAR(constraintError(g, make(ConstraintType::Vertical, 1)), 10, 1e-12);
    CHECK_NEAR(constraintError(g, make(ConstraintType::Horizontal, 99)), 0, 0);  // missing: ignored
}

TEST(Solver, MakesALineHorizontal) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 1.5}), 1)};
    const SolveResult r = solveConstraints(g, {make(ConstraintType::Horizontal, 1)});
    CHECK(r.converged);
    CHECK_NEAR(g[0].a.y, g[0].b.y, 1e-4);
    // Moved the least: both ends meet in the middle.
    CHECK_NEAR(g[0].a.y, 0.75, 0.01);
    CHECK_NEAR(length(g[0]), 30, 0.1);
}

TEST(Solver, LeavesUnconstrainedGeometryAlone) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 1.5}), 1),
                             withId(Primitive::line({5, 5}, {7, 9}), 2)};
    const Primitive before = g[1];
    solveConstraints(g, {make(ConstraintType::Horizontal, 1)});
    CHECK(g[1] == before);
}

TEST(Solver, RectangleTidiesUp) {
    // A rough rectangle with joins, H/V sides.
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {40, 1}), 1),
                             withId(Primitive::line({40, 1}, {41, 25}), 2),
                             withId(Primitive::line({41, 25}, {-0.5, 24}), 3),
                             withId(Primitive::line({-0.5, 24}, {0, 0}), 4)};
    std::vector<Constraint> c;
    for (PrimitiveId i = 1; i <= 4; ++i)
        c.push_back(make(ConstraintType::Coincident, i, i % 4 + 1, PointRef::End, PointRef::Start));
    c.push_back(make(ConstraintType::Horizontal, 1));
    c.push_back(make(ConstraintType::Vertical, 2));
    c.push_back(make(ConstraintType::Horizontal, 3));
    c.push_back(make(ConstraintType::Vertical, 4));
    const SolveResult r = solveConstraints(g, c);
    CHECK(r.converged);
    for (const auto& k : c) CHECK(constraintError(g, k) < 1e-4);
    CHECK_NEAR(length(g[0]), length(g[2]), 1e-3);
}

TEST(Solver, PerpendicularAndEqualLength) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {20, 3}), 1),
                             withId(Primitive::line({20, 3}, {17, 22}), 2)};
    std::vector<Constraint> c{make(ConstraintType::Coincident, 1, 2, PointRef::End, PointRef::Start),
                              make(ConstraintType::Perpendicular, 1, 2), make(ConstraintType::EqualLength, 1, 2)};
    const SolveResult r = solveConstraints(g, c);
    CHECK(r.converged);
    CHECK_NEAR(dot(normalized(g[0].b - g[0].a), normalized(g[1].b - g[1].a)), 0, 1e-5);
    CHECK_NEAR(length(g[0]), length(g[1]), 1e-4);
}

TEST(Solver, ConcentricAndEqualRadius) {
    std::vector<Primitive> g{withId(Primitive::circle({0, 0}, 10), 1), withId(Primitive::circle({0.5, 0.3}, 10.4), 2)};
    const SolveResult r = solveConstraints(g, {make(ConstraintType::Concentric, 1, 2), make(ConstraintType::EqualRadius, 1, 2)});
    CHECK(r.converged);
    CHECK_NEAR(distance(g[0].centre, g[1].centre), 0, 1e-4);
    CHECK_NEAR(g[0].radius, g[1].radius, 1e-4);
    CHECK_NEAR(g[0].radius, 10.2, 0.01);
}

TEST(Solver, TangentLineArcKeepsArcConsistent) {
    const Primitive arc = Primitive::arcThrough({20, 0}, {27, 3}, {30, 10});  // not quite tangent
    std::vector<Primitive> g{withId(Primitive::line({0, 1}, {20, 0}), 1), withId(arc, 2)};
    std::vector<Constraint> c{make(ConstraintType::Coincident, 1, 2, PointRef::End, PointRef::Start),
                              make(ConstraintType::Tangent, 1, 2, PointRef::End, PointRef::Start)};
    const SolveResult r = solveConstraints(g, c);
    CHECK(r.converged);
    CHECK(constraintError(g, c[1]) < 1e-4);
    const Primitive& a = g[1];
    CHECK_NEAR(distance(a.a, a.centre), a.radius, 1e-4);  // ends still on the circle
    CHECK_NEAR(distance(a.b, a.centre), a.radius, 1e-4);
}

TEST(Solver, ConflictReportsFailure) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 1}), 1)};
    const SolveResult r = solveConstraints(g, {make(ConstraintType::Horizontal, 1), make(ConstraintType::Vertical, 1)});
    CHECK(!r.converged);
}

TEST(Solver, NoConstraintsIsConverged) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {30, 1}), 1)};
    CHECK(solveConstraints(g, {}).converged);
}

TEST(Constraints, AnchorPositions) {
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {10, 0}), 1), withId(Primitive::line({10, 0}, {10, 10}), 2),
                             withId(Primitive::circle({50, 50}, 5), 3)};
    const Vec2 h = constraintAnchor(g, make(ConstraintType::Horizontal, 1));
    CHECK(h == Vec2(5, 0));
    const Vec2 p = constraintAnchor(g, make(ConstraintType::Perpendicular, 1, 2));
    CHECK(p == Vec2(10, 0));
    CHECK(constraintAnchor(g, make(ConstraintType::Concentric, 3, 3)) == Vec2(50, 50));
}
