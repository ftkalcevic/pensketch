#include "pensketch/primitive.h"
#include "testing.h"

using namespace pensketch;

TEST(Primitive, LineBasics) {
    const Primitive p = Primitive::line({0, 0}, {3, 4});
    CHECK_NEAR(length(p), 5, 1e-12);
    CHECK(pointAt(p, 0.5) == Vec2(1.5, 2));
    CHECK_NEAR(distanceTo(p, {4, -3}), 5, 1e-12);  // perpendicular from the start
    CHECK(p.hasEnds());
}

TEST(Primitive, ArcThroughThreePoints) {
    // Quarter circle radius 10 about the origin, from (10,0) to (0,10) via 45 degrees.
    const double s = std::sqrt(0.5) * 10;
    const Primitive a = Primitive::arcThrough({10, 0}, {s, s}, {0, 10});
    CHECK(a.kind == PrimitiveKind::Arc);
    CHECK_NEAR(a.centre.x, 0, 1e-9);
    CHECK_NEAR(a.centre.y, 0, 1e-9);
    CHECK_NEAR(a.radius, 10, 1e-9);
    CHECK(a.ccw);
    CHECK_NEAR(sweep(a), kPi / 2, 1e-9);
    CHECK_NEAR(length(a), 5 * kPi, 1e-9);
    const Vec2 m = pointAt(a, 0.5);
    CHECK_NEAR(m.x, s, 1e-9);
    CHECK_NEAR(m.y, s, 1e-9);
}

TEST(Primitive, ArcTheOtherWayRound) {
    // Same ends, but through (-10, 0)... i.e. the long way: 270 degrees clockwise.
    const Primitive a = Primitive::arcThrough({10, 0}, {0, -10}, {0, 10});
    CHECK(!a.ccw);
    CHECK_NEAR(sweep(a), -1.5 * kPi, 1e-9);
    const Vec2 m = pointAt(a, 1.0 / 3.0);
    CHECK_NEAR(m.x, 0, 1e-9);
    CHECK_NEAR(m.y, -10, 1e-9);
}

TEST(Primitive, CollinearPointsGiveLine) {
    const Primitive a = Primitive::arcThrough({0, 0}, {1, 1}, {2, 2});
    CHECK(a.kind == PrimitiveKind::Line);
}

TEST(Primitive, TangentDirections) {
    const Primitive ln = Primitive::line({0, 0}, {5, 0});
    CHECK_NEAR(tangentAt(ln, PointRef::Start).x, 1, 1e-12);
    const double s = std::sqrt(0.5) * 10;
    const Primitive a = Primitive::arcThrough({10, 0}, {s, s}, {0, 10});
    const Vec2 t0 = tangentAt(a, PointRef::Start);  // travelling towards +y at (10,0)
    CHECK_NEAR(t0.x, 0, 1e-9);
    CHECK_NEAR(t0.y, 1, 1e-9);
    const Vec2 t1 = tangentAt(a, PointRef::End);  // towards -x at (0,10)
    CHECK_NEAR(t1.x, -1, 1e-9);
}

TEST(Primitive, CircleAndPoints) {
    const Primitive c = Primitive::circle({1, 2}, 3);
    CHECK(!c.hasEnds());
    CHECK_NEAR(length(c), 6 * kPi, 1e-12);
    CHECK_NEAR(distanceTo(c, {1, 2}), 3, 1e-12);
    CHECK_NEAR(distanceTo(c, {7, 2}), 3, 1e-12);
    CHECK(pointOf(c, PointRef::Centre) == Vec2(1, 2));
    const auto poly = toPolyline(c, 0.1);
    CHECK(poly.size() > 24);
    for (Vec2 p : poly) CHECK_NEAR(distance(p, {1, 2}), 3, 1e-9);
}

TEST(Primitive, ArcDistance) {
    const double s = std::sqrt(0.5) * 10;
    const Primitive a = Primitive::arcThrough({10, 0}, {s, s}, {0, 10});
    CHECK_NEAR(distanceTo(a, {s * 1.2, s * 1.2}), 2, 1e-9);      // beside the arc
    CHECK_NEAR(distanceTo(a, {10, -5}), 5, 1e-9);                // past the start: to the end point
}

TEST(Primitive, PolylineEndsExact) {
    const double s = std::sqrt(0.5) * 10;
    const Primitive a = Primitive::arcThrough({10, 0}, {s, s}, {0, 10});
    const auto poly = toPolyline(a, 0.5);
    CHECK(poly.front() == a.a);
    CHECK(poly.back() == a.b);
    CHECK_EQ(toPolyline(Primitive::line({0, 0}, {1, 1}), 0.1).size(), std::size_t(2));
}

TEST(Primitive, Bounds) {
    const Rect r = bounds(Primitive::circle({0, 0}, 5));
    CHECK_NEAR(r.minX, -5, 1e-6);
    CHECK_NEAR(r.maxY, 5, 0.05);
}
