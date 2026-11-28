#include "pensketch/geometry.h"
#include "testing.h"

using namespace pensketch;

TEST(Geometry, VectorArithmetic) {
    const Vec2 a{1, 2}, b{3, -4};
    CHECK(a + b == Vec2(4, -2));
    CHECK(a - b == Vec2(-2, 6));
    CHECK(a * 2 == Vec2(2, 4));
    CHECK_NEAR(dot(a, b), -5, 1e-12);
    CHECK_NEAR(cross(a, b), -10, 1e-12);
    CHECK_NEAR(length(b), 5, 1e-12);
}

TEST(Geometry, NormalizedZeroIsZero) {
    CHECK(normalized(Vec2{}) == Vec2{});
    CHECK_NEAR(length(normalized(Vec2{3, 4})), 1, 1e-12);
}

TEST(Geometry, PerpIsRotated90) {
    const Vec2 p = perp(Vec2{1, 0});
    CHECK_NEAR(p.x, 0, 1e-12);
    CHECK_NEAR(p.y, 1, 1e-12);
}

TEST(Geometry, ClosestPointClampsToEnds) {
    double t = -1;
    Vec2 c = closestPointOnSegment({5, 5}, {0, 0}, {10, 0}, &t);
    CHECK_NEAR(c.x, 5, 1e-12);
    CHECK_NEAR(t, 0.5, 1e-12);
    c = closestPointOnSegment({-3, 1}, {0, 0}, {10, 0}, &t);
    CHECK(c == Vec2(0, 0));
    CHECK_NEAR(t, 0, 1e-12);
    c = closestPointOnSegment({20, 1}, {0, 0}, {10, 0}, &t);
    CHECK(c == Vec2(10, 0));
}

TEST(Geometry, DegenerateSegmentIsAPoint) {
    CHECK_NEAR(distancePointSegment({3, 4}, {0, 0}, {0, 0}), 5, 1e-12);
}

TEST(Geometry, SegmentsIntersect) {
    CHECK(segmentsIntersect({0, 0}, {10, 10}, {0, 10}, {10, 0}));     // X
    CHECK(!segmentsIntersect({0, 0}, {10, 0}, {0, 1}, {10, 1}));      // parallel
    CHECK(segmentsIntersect({0, 0}, {10, 0}, {10, 0}, {10, 5}));      // touching ends
    CHECK(segmentsIntersect({0, 0}, {10, 0}, {5, 0}, {15, 0}));       // collinear overlap
    CHECK(!segmentsIntersect({0, 0}, {10, 0}, {11, 0}, {15, 0}));     // collinear apart
}

TEST(Geometry, SegmentSegmentDistance) {
    CHECK_NEAR(distanceSegmentSegment({0, 0}, {10, 0}, {0, 3}, {10, 3}), 3, 1e-12);
    CHECK_NEAR(distanceSegmentSegment({0, 0}, {10, 10}, {0, 10}, {10, 0}), 0, 1e-12);
    CHECK_NEAR(distanceSegmentSegment({0, 0}, {1, 0}, {4, 4}, {4, 8}), 5, 1e-12);
}

TEST(Geometry, RectGrowsAndTests) {
    Rect r;
    CHECK(r.empty());
    CHECK_NEAR(r.width(), 0, 0);
    r.add({1, 2});
    r.add({-1, 5});
    CHECK(!r.empty());
    CHECK_NEAR(r.width(), 2, 1e-12);
    CHECK_NEAR(r.height(), 3, 1e-12);
    CHECK(r.contains({0, 3}));
    CHECK(!r.contains({2, 3}));
    Rect o;
    o.add({0.5, 4});
    o.add({3, 9});
    CHECK(r.intersects(o));
    Rect far;
    far.add({10, 10});
    CHECK(!r.intersects(far));
    CHECK(r.inflated(9).intersects(far));
    CHECK(!Rect{}.intersects(r));
}
