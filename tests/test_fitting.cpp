#include "pensketch/fitting.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;

namespace {
int count(const StrokeFit& f, PrimitiveKind k) {
    int n = 0;
    for (const auto& p : f.primitives) n += p.kind == k;
    return n;
}
// Consecutive primitives share ends exactly.
bool chained(const StrokeFit& f) {
    for (std::size_t i = 1; i < f.primitives.size(); ++i)
        if (distance(f.primitives[i - 1].b, f.primitives[i].a) > 1e-9) return false;
    if (f.closed && f.primitives.size() > 1 && distance(f.primitives.back().b, f.primitives.front().a) > 1e-9)
        return false;
    return true;
}
}  // namespace

TEST(Fitting, FitLineExact) {
    const LineFit f = fitLine({{0, 0}, {1, 1}, {2, 2}, {3, 3}});
    CHECK_NEAR(f.rms, 0, 1e-12);
    CHECK_NEAR(f.a.x, 0, 1e-12);
    CHECK_NEAR(f.b.y, 3, 1e-12);
}

TEST(Fitting, FitLineNoisy) {
    std::vector<Vec2> pts;
    testhelp::Wobble w(0.2);
    for (int i = 0; i <= 100; ++i) pts.push_back({i * 0.5, 10 + w.next()});
    const LineFit f = fitLine(pts);
    CHECK(f.rms < 0.15);
    CHECK(f.maxErr <= 0.25);
    CHECK_NEAR(f.a.y, 10, 0.1);
    CHECK_NEAR(f.b.y, 10, 0.1);
    CHECK(f.b.x > f.a.x);  // keeps drawing direction
}

TEST(Fitting, FitLineKeepsDirectionWhenDrawnBackwards) {
    const LineFit f = fitLine({{5, 0}, {4, 0}, {3, 0}});
    CHECK_NEAR(f.a.x, 5, 1e-12);
    CHECK_NEAR(f.b.x, 3, 1e-12);
}

TEST(Fitting, FitCircleExactAndNoisy) {
    std::vector<Vec2> pts;
    for (int i = 0; i < 40; ++i) {
        const double a = i * 2 * kPi / 40;
        pts.push_back({3 + 7 * std::cos(a), -2 + 7 * std::sin(a)});
    }
    CircleFit f = fitCircle(pts);
    CHECK(f.ok);
    CHECK_NEAR(f.centre.x, 3, 1e-9);
    CHECK_NEAR(f.centre.y, -2, 1e-9);
    CHECK_NEAR(f.radius, 7, 1e-9);

    testhelp::Wobble w(0.2);
    for (auto& p : pts) p += Vec2{w.next(), w.next()};
    f = fitCircle(pts);
    CHECK(f.ok);
    CHECK_NEAR(f.radius, 7, 0.1);
    CHECK(f.rms < 0.2);
}

TEST(Fitting, FitCirclePartialArc) {
    std::vector<Vec2> pts;
    for (int i = 0; i <= 20; ++i) {
        const double a = i * (kPi / 3) / 20;  // 60 degrees
        pts.push_back({50 * std::cos(a), 50 * std::sin(a)});
    }
    const CircleFit f = fitCircle(pts);
    CHECK(f.ok);
    CHECK_NEAR(f.radius, 50, 1e-6);
}

TEST(Fitting, FitCircleRejectsLine) {
    const CircleFit f = fitCircle({{0, 0}, {1, 0}, {2, 0}, {3, 0}});
    CHECK(!f.ok || f.radius > 1e6);
}

TEST(Fitting, ResampleSpacing) {
    const auto out = resample({{0, 0}, {10, 0}}, 1.0);
    CHECK_EQ(out.size(), std::size_t(11));
    for (std::size_t i = 1; i < out.size(); ++i) CHECK_NEAR(distance(out[i - 1], out[i]), 1.0, 1e-9);
    CHECK(out.back() == Vec2(10, 0));
    CHECK_NEAR(pathLength({{0, 0}, {3, 4}, {3, 10}}), 11, 1e-12);
}

TEST(Fitting, CornersOfAnL) {
    const auto pts = resample({{0, 0}, {20, 0}, {20, 20}}, 0.8);
    const auto c = findCorners(pts, 35);
    CHECK_EQ(c.size(), std::size_t(3));
    CHECK(distance(pts[c[1]], {20, 0}) < 1.5);
}

TEST(Fitting, NoCornersOnASmoothArc) {
    std::vector<Vec2> raw;
    for (int i = 0; i <= 90; ++i) raw.push_back({30 * std::cos(i * kPi / 180), 30 * std::sin(i * kPi / 180)});
    const auto c = findCorners(resample(raw, 1.0), 35);
    CHECK_EQ(c.size(), std::size_t(2));
}

TEST(Fitting, StraightStrokeIsOneLine) {
    const Stroke s = PathBuilder({0, 0}, 0.15).lineTo({40, 3}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(1));
    CHECK(f.primitives[0].kind == PrimitiveKind::Line);
    CHECK(!f.closed);
    CHECK_NEAR(f.primitives[0].a.x, 0, 0.3);
    CHECK_NEAR(f.primitives[0].b.y, 3, 0.3);
}

TEST(Fitting, LShapeIsTwoJoinedLines) {
    const Stroke s = PathBuilder({0, 0}, 0.15).lineTo({30, 0}).lineTo({30, 20}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(2));
    CHECK_EQ(count(f, PrimitiveKind::Line), 2);
    CHECK(chained(f));
    CHECK_NEAR(f.primitives[0].b.x, 30, 0.4);  // the corner lands on the real corner
    CHECK_NEAR(f.primitives[0].b.y, 0, 0.4);
}

TEST(Fitting, RectangleIsFourLinesClosed) {
    const Stroke s = PathBuilder({0, 0}, 0.2).lineTo({40, 0}).lineTo({40, 25}).lineTo({0, 25}).lineTo({0, 0.5}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(4));
    CHECK_EQ(count(f, PrimitiveKind::Line), 4);
    CHECK(f.closed);
    CHECK(chained(f));
}

TEST(Fitting, CircleStrokeIsCircle) {
    const StrokeFit f = fitStroke(testhelp::circleStroke({10, 10}, 15, 0.25, 365));
    CHECK_EQ(f.primitives.size(), std::size_t(1));
    CHECK(f.primitives[0].kind == PrimitiveKind::Circle);
    CHECK_NEAR(f.primitives[0].radius, 15, 0.3);
    CHECK_NEAR(f.primitives[0].centre.x, 10, 0.3);
    CHECK(f.closed);
}

TEST(Fitting, ArcStrokeIsArc) {
    const StrokeFit f = fitStroke(testhelp::circleStroke({0, 0}, 25, 0.15, 120));
    CHECK_EQ(f.primitives.size(), std::size_t(1));
    CHECK(f.primitives[0].kind == PrimitiveKind::Arc);
    CHECK_NEAR(f.primitives[0].radius, 25, 0.5);
    CHECK_NEAR(std::fabs(sweep(f.primitives[0])), 120 * kPi / 180, 0.05);
}

TEST(Fitting, SlotShapeIsLinesAndArcs) {
    // A slot: line, half circle, line back, half circle.
    const Stroke s = PathBuilder({0, 0}, 0.15)
                         .lineTo({40, 0})
                         .arc({40, 10}, 180)
                         .lineTo({0, 20})
                         .arc({0, 10}, 180)
                         .stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(count(f, PrimitiveKind::Line), 2);
    CHECK_EQ(count(f, PrimitiveKind::Arc), 2);
    CHECK(f.closed);
    CHECK(chained(f));
    for (const auto& p : f.primitives)
        if (p.kind == PrimitiveKind::Arc) CHECK_NEAR(p.radius, 10, 0.6);
}

TEST(Fitting, DotGivesNothing) {
    Stroke s;
    s.points = {{{5, 5}}, {{5.05, 5.02}}};
    CHECK(fitStroke(s).primitives.empty());
    Stroke one;
    one.points = {{{1, 1}}};
    CHECK(fitStroke(one).primitives.empty());
}

TEST(Fitting, SourceIdCopied) {
    Stroke s = PathBuilder({0, 0}).lineTo({20, 0}).stroke();
    s.id = 42;
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives[0].source, StrokeId(42));
    CHECK_EQ(f.primitives[0].id, PrimitiveId(0));
}

TEST(Fitting, ClearArcIsArcButShallowBowIsLine) {
    // A quarter circle is clearly curved; 40 degrees of a big circle is a
    // bowed line as far as a hand-drawn sketch goes (tap to change, later).
    CHECK_EQ(count(fitStroke(testhelp::circleStroke({0, 0}, 40, 0.0, 90)), PrimitiveKind::Arc), 1);
    const StrokeFit bow = fitStroke(testhelp::circleStroke({0, 0}, 40, 0.0, 40));
    CHECK_EQ(bow.primitives.size(), std::size_t(1));
    CHECK_EQ(count(bow, PrimitiveKind::Line), 1);
}

TEST(Fitting, OvershootHookAtCornerIsCutOff) {
    // Overshoot the top right corner, come back, then go down and along.
    for (double wobble : {0.0, 0.15, 0.3}) {
        const Stroke s = PathBuilder({0, 0}, wobble)
                             .lineTo({63, -2}).lineTo({65.5, -1.7}).lineTo({62.8, 1.5})
                             .lineTo({63.5, 44}).lineTo({0, 43}).stroke();
        const StrokeFit f = fitStroke(s);
        CHECK_EQ(f.primitives.size(), std::size_t(3));
        CHECK_EQ(count(f, PrimitiveKind::Line), 3);
        CHECK(chained(f));
        if (f.primitives.size() == 3) CHECK(distance(f.primitives[0].b, {62.8, -2}) < 1.5);
    }
}

TEST(Fitting, LandingFlickIsDropped) {
    for (double wobble : {0.0, 0.15, 0.3}) {
        const Stroke s = PathBuilder({1.5, 2.5}, wobble).lineTo({0, 0}).lineTo({50, 0}).lineTo({50, 30}).stroke();
        const StrokeFit f = fitStroke(s);
        CHECK_EQ(f.primitives.size(), std::size_t(2));
        CHECK_EQ(count(f, PrimitiveKind::Line), 2);
    }
}

TEST(Fitting, LiftingFlickIsDropped) {
    const Stroke s = PathBuilder({0, 0}, 0.15).lineTo({50, 0}).lineTo({50, 30}).lineTo({48.5, 27.5}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(2));
    CHECK_EQ(count(f, PrimitiveKind::Line), 2);
}

TEST(Fitting, BowedHandDrawnLineStaysOneLine) {
    // A 72 mm line that sags about 3 mm and comes back up, as a pen does.
    const Stroke s = PathBuilder({0, 0}, 0.1).lineTo({20, -2.2}).lineTo({50, -3.4}).lineTo({72, -0.5}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(1));
    CHECK_EQ(count(f, PrimitiveKind::Line), 1);
}

TEST(Fitting, CornerSharperThanCornerAngleIsKept) {
    // Two 40 mm lines meeting at 45 degrees (a chamfer's corner).
    const double a = 45.0 * kPi / 180.0;
    const Stroke s = PathBuilder({0, 0}, 0.1).lineTo({40, 0}).lineTo({40 + 40 * std::cos(a), 40 * std::sin(a)}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(count(f, PrimitiveKind::Line), 2);
}

TEST(Fitting, GentleBendIsOneLine) {
    // A 15 degree bend in a 80 mm stroke: one line still covers it, and that
    // is what a hand-drawn "straight" line looks like.
    const double a = 15.0 * kPi / 180.0;
    const Stroke s = PathBuilder({0, 0}, 0.1).lineTo({40, 0}).lineTo({40 + 40 * std::cos(a), 40 * std::sin(a)}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(1));
}

TEST(Fitting, CircleWithLeadInAndOverlapIsACircle) {
    // Start inside, run onto the circle, go round once and a bit past.
    Stroke s = PathBuilder({12, 3}, 0.15).lineTo({20, 0}).arc({0, 0}, 380).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(1));
    CHECK_EQ(count(f, PrimitiveKind::Circle), 1);
    if (!f.primitives.empty()) CHECK_NEAR(f.primitives[0].radius, 20, 1.0);
}

TEST(Fitting, LopsidedCircleIsACircle) {
    // An oval 1.5 times as wide as it is tall, drawn as a circle.
    Stroke s;
    for (int i = 0; i <= 380; i += 2) {
        const double t = i * kPi / 180.0;
        StrokePoint sp;
        sp.pos = {30 * std::cos(t), 20 * std::sin(t)};
        sp.timeMs = i;
        sp.pressure = 0.6;
        s.points.push_back(sp);
    }
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(f.primitives.size(), std::size_t(1));
    CHECK_EQ(count(f, PrimitiveKind::Circle), 1);
}

TEST(Fitting, OpenRectangleStrokeIsFourLines) {
    // Corners not quite closed: the last side stops short of the start.
    const Stroke s = PathBuilder({0, 0}, 0.2).lineTo({40, 1}).lineTo({39, 26}).lineTo({1, 25}).lineTo({0.5, 4}).stroke();
    const StrokeFit f = fitStroke(s);
    CHECK_EQ(count(f, PrimitiveKind::Line), 4);
    CHECK_EQ(count(f, PrimitiveKind::Arc), 0);
}
