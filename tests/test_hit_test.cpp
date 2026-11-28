#include "pensketch/hit_test.h"
#include "testing.h"

using namespace pensketch;

namespace {
Stroke line(Vec2 a, Vec2 b, double width = 1.0) {
    Stroke s;
    s.style.widthMm = width;
    s.points = {{a, 0, 1.0}, {b, 10, 1.0}};
    return s;
}
const PressureCurve kFull{1.0, 1.0};  // width independent of pressure
}  // namespace

TEST(HitTest, EraserCrossingLineHits) {
    const Stroke s = line({0, 0}, {10, 0});
    CHECK(eraserHitsStroke(s, {5, -5}, {5, 5}, 0.1, kFull));
}

TEST(HitTest, EraserNearbyWithinReachHits) {
    const Stroke s = line({0, 0}, {10, 0}, 1.0);  // half width 0.5
    // Eraser radius 1 at distance 1.4: reach is 1.5.
    CHECK(eraserHitsStroke(s, {5, 1.4}, {5, 1.4}, 1.0, kFull));
    CHECK(!eraserHitsStroke(s, {5, 1.6}, {5, 1.6}, 1.0, kFull));
}

TEST(HitTest, FarAwayMisses) {
    const Stroke s = line({0, 0}, {10, 0});
    CHECK(!eraserHitsStroke(s, {50, 50}, {60, 60}, 2.0, kFull));
}

TEST(HitTest, SinglePointStroke) {
    Stroke s;
    s.style.widthMm = 2.0;
    s.points = {{{3, 3}, 0, 1.0}};
    CHECK(eraserHitsStroke(s, {0, 3}, {10, 3}, 0.1, kFull));
    CHECK(!eraserHitsStroke(s, {0, 10}, {10, 10}, 0.1, kFull));
}

TEST(HitTest, EmptyStrokeNeverHit) {
    Stroke s;
    CHECK(!eraserHitsStroke(s, {0, 0}, {0, 0}, 100, kFull));
}

TEST(HitTest, FindsAllHitStrokesInOrder) {
    Document d;
    const auto a = d.add(line({0, 0}, {10, 0}));
    d.add(line({0, 20}, {10, 20}));
    const auto c = d.add(line({0, 2}, {10, 2}));
    auto hits = strokesHitByEraser(d, {5, -1}, {5, 3}, 0.2, kFull);
    CHECK_EQ(hits.size(), std::size_t(2));
    CHECK_EQ(hits[0], a);
    CHECK_EQ(hits[1], c);
}
