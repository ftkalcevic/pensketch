#include "pensketch/stroke_geometry.h"
#include "testing.h"

using namespace pensketch;

namespace {
std::vector<StrokePoint> pts(std::initializer_list<Vec2> v, double pressure = 1.0) {
    std::vector<StrokePoint> out;
    double t = 0;
    for (auto p : v) {
        StrokePoint sp;
        sp.pos = p;
        sp.timeMs = t;
        sp.pressure = pressure;
        t += 5;
        out.push_back(sp);
    }
    return out;
}

// Signed area (shoelace); absolute value is the area for simple polygons.
double area(const std::vector<Vec2>& poly) {
    double a = 0;
    for (std::size_t i = 0; i < poly.size(); ++i) a += cross(poly[i], poly[(i + 1) % poly.size()]);
    return 0.5 * a;
}
}  // namespace

TEST(StrokeGeometry, DecimateKeepsEnds) {
    auto in = pts({{0, 0}, {0.01, 0}, {0.02, 0}, {1, 0}, {1.005, 0}});
    auto out = decimate(in, 0.1);
    CHECK_EQ(out.size(), std::size_t(2));
    CHECK(out.front().pos == Vec2(0, 0));
    CHECK(out.back().pos == Vec2(1.005, 0));
}

TEST(StrokeGeometry, DecimateLeavesShortInputAlone) {
    auto in = pts({{0, 0}, {0, 0}});
    CHECK_EQ(decimate(in, 1.0).size(), std::size_t(2));
}

TEST(StrokeGeometry, SmoothPassesThroughInputPoints) {
    auto in = pts({{0, 0}, {10, 0}, {10, 10}, {0, 10}});
    auto out = smoothCatmullRom(in, 1.0);
    CHECK(out.size() > in.size());
    for (const auto& p : in) {
        bool found = false;
        for (const auto& q : out)
            if (distance(p.pos, q.pos) < 1e-9) found = true;
        CHECK(found);
    }
    CHECK(out.front().pos == in.front().pos);
    CHECK(out.back().pos == in.back().pos);
}

TEST(StrokeGeometry, SmoothRespectsSpacing) {
    auto in = pts({{0, 0}, {10, 0}, {20, 0}});
    auto out = smoothCatmullRom(in, 0.5);
    for (std::size_t i = 1; i < out.size(); ++i) CHECK(distance(out[i].pos, out[i - 1].pos) <= 0.5 + 1e-9);
}

TEST(StrokeGeometry, SmoothStraightLineStaysStraight) {
    auto in = pts({{0, 0}, {5, 0}, {10, 0}, {15, 0}});
    for (const auto& p : smoothCatmullRom(in, 0.3)) CHECK_NEAR(p.pos.y, 0, 1e-9);
}

TEST(StrokeGeometry, SmoothInterpolatesPressureAndTime) {
    auto in = pts({{0, 0}, {10, 0}, {20, 0}});
    in[1].pressure = 0.0;
    auto out = smoothCatmullRom(in, 2.5);
    // Find the sample half-way along the first segment.
    for (const auto& p : out) {
        if (std::fabs(p.pos.x - 5.0) < 1e-6) {
            CHECK_NEAR(p.pressure, 0.5, 1e-9);
            CHECK_NEAR(p.timeMs, 2.5, 1e-9);
        }
    }
}

TEST(StrokeGeometry, SinglePointGivesCircle) {
    Stroke s;
    s.style.widthMm = 2.0;
    s.points = pts({{5, 5}});
    PressureCurve c{0.0, 1.0};
    auto poly = strokeOutline(s, c);
    CHECK(poly.size() >= 8);
    for (const auto& p : poly) CHECK_NEAR(distance(p, {5, 5}), 1.0, 1e-9);
}

TEST(StrokeGeometry, EmptyStrokeGivesNothing) {
    Stroke s;
    CHECK(strokeOutline(s, PressureCurve{}).empty());
}

TEST(StrokeGeometry, RepeatedPointIsADot) {
    Stroke s;
    s.style.widthMm = 1.0;
    s.points = pts({{1, 1}, {1, 1}, {1, 1}});
    auto poly = strokeOutline(s, PressureCurve{1.0, 1.0});
    for (const auto& p : poly) CHECK_NEAR(distance(p, {1, 1}), 0.5, 1e-9);
}

TEST(StrokeGeometry, StraightOutlineHasExpectedArea) {
    // A 10 mm line, 2 mm wide at full pressure: a 10x2 rectangle plus two half
    // discs of radius 1 = 20 + pi.
    Stroke s;
    s.style.widthMm = 2.0;
    s.points = pts({{0, 0}, {10, 0}});
    OutlineOptions o;
    o.capSegments = 64;
    auto poly = strokeOutline(s, PressureCurve{1.0, 1.0}, o);
    CHECK_NEAR(std::fabs(area(poly)), 20 + kPi, 0.01);
    // Every outline point is within half the width of the centre line.
    for (const auto& p : poly) CHECK(distancePointSegment(p, {0, 0}, {10, 0}) <= 1.0 + 1e-9);
}

TEST(StrokeGeometry, PressureChangesWidth) {
    Stroke light, firm;
    light.style.widthMm = firm.style.widthMm = 2.0;
    light.points = pts({{0, 0}, {10, 0}}, 0.1);
    firm.points = pts({{0, 0}, {10, 0}}, 1.0);
    PressureCurve c;
    CHECK(std::fabs(area(strokeOutline(light, c))) < std::fabs(area(strokeOutline(firm, c))));
}

TEST(StrokeGeometry, CirclePolygon) {
    auto poly = circlePolygon({1, 2}, 3, 12);
    CHECK_EQ(poly.size(), std::size_t(12));
    for (const auto& p : poly) CHECK_NEAR(distance(p, {1, 2}), 3, 1e-12);
    CHECK_EQ(circlePolygon({0, 0}, 1, 1).size(), std::size_t(3));
}
