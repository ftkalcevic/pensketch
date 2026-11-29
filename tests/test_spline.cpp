// Splines: fitting, closed curves, constraints at their ends, the shape cycle,
// chains turned into one spline, the file format, hit testing and dragging.
#include <cmath>

#include "pensketch/edit.h"
#include "pensketch/ink_controller.h"
#include "pensketch/sketch_io.h"
#include "pensketch/spline.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;
using testhelp::Wobble;

namespace {

Vec2 sCurve(double x) { return {x, 10.0 * std::sin(x / 15.0)}; }

std::vector<Vec2> sPoints(double wobble) {
    Wobble w(wobble, 777);
    std::vector<Vec2> pts;
    for (int i = 0; i <= 180; ++i) {
        const Vec2 p = sCurve(i * 0.5);
        pts.push_back(p + Vec2{w.next(), w.next()});
    }
    return pts;
}

// Furthest distance from the spline to the true S curve.
double offTrue(const Primitive& s) {
    double worst = 0;
    for (int i = 0; i <= 200; ++i) {
        const Vec2 q = pointAt(s, i / 200.0);
        double best = 1e9;
        for (int k = 0; k <= 900; ++k) best = std::min(best, distance(q, sCurve(k * 0.1)));
        worst = std::max(worst, best);
    }
    return worst;
}

Constraint cons(ConstraintType t, PrimitiveId p1, PointRef r1, PrimitiveId p2, PointRef r2) {
    static ConstraintId next = 5000;
    Constraint c;
    c.id = next++;
    c.type = t;
    c.p1 = p1;
    c.r1 = r1;
    c.p2 = p2;
    c.r2 = r2;
    return c;
}

PenEvent ev(PenAction a, Vec2 p, double& t) {
    PenEvent e;
    e.action = a;
    e.kind = PointerKind::Pen;
    e.pointerId = 1;
    e.pos = p;
    e.timeMs = (t += 4);
    e.pressure = 0.6;
    e.hasPressure = true;
    return e;
}

void draw(InkController& ink, const Stroke& s, double& t) {
    for (std::size_t i = 0; i < s.points.size(); ++i)
        ink.handle(ev(i == 0 ? PenAction::Down : i + 1 == s.points.size() ? PenAction::Up : PenAction::Move,
                      s.points[i].pos, t));
}

void tap(InkController& ink, Vec2 p, double& t) {
    ink.handle(ev(PenAction::Down, p, t));
    ink.handle(ev(PenAction::Up, p, t));
}

}  // namespace

TEST(Spline, KnotsAndBasis) {
    const auto k = splineKnots(6, false);
    CHECK_EQ(k.size(), static_cast<std::size_t>(10));
    CHECK_NEAR(k[3], 0.0, 1e-12);
    CHECK_NEAR(k[6], 1.0, 1e-12);
    // Weights sum to one everywhere (open and closed).
    for (bool closed : {false, true})
        for (double t : {0.0, 0.13, 0.5, 0.77, 0.999}) {
            std::size_t idx[4];
            double w[4];
            splineBasis(6, closed, t, idx, w);
            CHECK_NEAR(w[0] + w[1] + w[2] + w[3], 1.0, 1e-12);
        }
    // Clamped: the curve starts and ends on the end control points.
    const std::vector<Vec2> c{{0, 0}, {10, 10}, {20, -10}, {30, 0}};
    CHECK_NEAR(splinePoint(c, false, 0.0).x, 0.0, 1e-12);
    CHECK_NEAR(splinePoint(c, false, 1.0).x, 30.0, 1e-12);
}

TEST(Spline, SmoothSCurveFitsWithFewControlPoints) {
    const auto pts = sPoints(0.0);
    SplineFitOptions o;
    o.tolMm = 0.1;
    o.start = pts.front();
    o.end = pts.back();
    const SplineFit f = fitSpline(pts, o);
    CHECK(f.ctrl.size() >= 4 && f.ctrl.size() <= 10);
    CHECK(f.rms <= 0.1);
    CHECK_NEAR(f.ctrl.front().x, 0.0, 1e-12);  // pinned ends
    CHECK_NEAR(f.ctrl.back().x, 90.0, 1e-12);
    CHECK(offTrue(Primitive::spline(f.ctrl)) < 0.25);
}

TEST(Spline, WobbleIsSmoothedNotFollowed) {
    const auto pts = sPoints(0.35);  // a shaky hand
    SplineFitOptions o;
    o.tolMm = 0.35;
    const SplineFit f = fitSpline(pts, o);
    CHECK(f.ctrl.size() <= 9);       // didn't chase the wobble with many points
    CHECK(f.rms <= 0.35);
    CHECK(offTrue(Primitive::spline(f.ctrl)) < 0.35);  // close to the curve that was meant (the wobble was 0.35)
}

TEST(Spline, ClosedSplineAroundAnEllipse) {
    std::vector<Vec2> pts;
    for (int i = 0; i < 120; ++i) {
        const double a = 2.0 * kPi * i / 120.0;
        pts.push_back({30 * std::cos(a), 18 * std::sin(a)});
    }
    SplineFitOptions o;
    o.closed = true;
    o.tolMm = 0.15;
    const SplineFit f = fitSpline(pts, o);
    CHECK(f.rms <= 0.15);
    const Primitive s = Primitive::spline(f.ctrl, true);
    CHECK(!s.hasEnds());
    CHECK(distance(pointAt(s, 0.0), pointAt(s, 1.0)) < 1e-9);  // it closes
    // An ellipse's perimeter (Ramanujan): about 153.2 mm.
    CHECK_NEAR(length(s), kPi * (3 * (30 + 18) - std::sqrt((3 * 30 + 18) * (30 + 3 * 18))), 1.0);
}

TEST(Spline, EndsWorkWithCoincidentAndTangentConstraints) {
    Primitive line = Primitive::line({-30, 0}, {0, 0});
    line.id = 1;
    Primitive s = Primitive::spline({{0, 0}, {10, 0}, {20, 10}, {30, 10}});
    s.id = 2;
    std::vector<Primitive> g{line, s};
    std::vector<Constraint> c{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start),
                              cons(ConstraintType::Tangent, 1, PointRef::End, 2, PointRef::Start)};
    for (const auto& k : c) CHECK(constraintError(g, k) < 1e-9);
    // Swing the line up: the spline's start follows and stays tangent.
    g[0].a = {-30, -12};
    const SolveResult r = solveConstraints(g, c);
    CHECK(r.converged);
    for (const auto& k : c) CHECK(constraintError(g, k) < 1e-4);
    CHECK(distance(g[1].a, g[1].ctrl.front()) < 1e-12);  // a kept in step with the control points
}

TEST(Spline, ShapeCycleOrder) {
    Primitive l = Primitive::line({0, 0}, {40, 0});
    CHECK(nextShape(l) == ShapeKind::Arc);
    Primitive a = Primitive::arcThrough({0, 0}, {20, 6}, {40, 0});
    CHECK(nextShape(a) == ShapeKind::Spline);
    Primitive s = Primitive::spline({{0, 0}, {10, 5}, {30, 5}, {40, 0}});
    CHECK(nextShape(s) == ShapeKind::None);
    Primitive c = Primitive::circle({0, 0}, 10);
    CHECK(nextShape(c) == ShapeKind::Spline);
    CHECK(nextShape(Primitive::spline({{0, 0}, {10, 0}, {10, 10}, {0, 10}}, true)) == ShapeKind::None);
    CHECK_EQ(shapeOptions(c).size(), static_cast<std::size_t>(3));  // no line or arc for a closed piece

    // Line -> Arc -> Spline -> None, keeping the ends and the join.
    l.id = 1;
    Primitive next = Primitive::line({40, 0}, {40, 30});
    next.id = 2;
    std::vector<Primitive> g{l, next};
    std::vector<Constraint> k{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start)};
    std::vector<Vec2> ink;
    const Primitive bow = Primitive::arcThrough({0, 0}, {20, 5}, {40, 0});
    for (int i = 0; i <= 60; ++i) ink.push_back(pointAt(bow, i / 60.0));
    CHECK(setShape(g, k, 1, ShapeKind::Arc, ink));
    CHECK_EQ(g[0].kind, PrimitiveKind::Arc);
    CHECK(setShape(g, k, 1, ShapeKind::Spline, ink));
    CHECK_EQ(g[0].kind, PrimitiveKind::Spline);
    CHECK_NEAR(g[0].b.x, 40.0, 1e-9);
    CHECK(distanceTo(g[0], {20, 5}) < 0.3);  // follows the ink
    CHECK_EQ(k.size(), static_cast<std::size_t>(1));
    CHECK(constraintError(g, k[0]) < 1e-9);
    CHECK(setShape(g, k, 1, ShapeKind::Line, ink));  // and back round
    CHECK_EQ(g[0].kind, PrimitiveKind::Line);
    CHECK(setShape(g, k, 1, ShapeKind::None, ink));
    CHECK_EQ(g.size(), static_cast<std::size_t>(1));
    CHECK(k.empty());
    // A circle becomes a closed spline.
    c.id = 9;
    std::vector<Primitive> gc{c};
    std::vector<Constraint> kc;
    CHECK(setShape(gc, kc, 9, ShapeKind::Spline, {}));
    CHECK(gc[0].closed);
    CHECK(distanceTo(gc[0], {10, 0}) < 0.2);
}

TEST(Spline, ChainOfPiecesBecomesOneSpline) {
    // A lead-in line, then an S made of two tangent arcs, then a tail line.
    Primitive lead = Primitive::line({-20, 0}, {0, 0});
    lead.id = 1;
    lead.source = 11;
    Primitive a1 = Primitive::arcThrough({0, 0}, Vec2{0, 15} + Vec2{std::sin(kPi / 4), -std::cos(kPi / 4)} * 15.0, {15, 15});
    a1.id = 2;
    a1.source = 12;
    Primitive a2 = Primitive::arcThrough({15, 15}, Vec2{30, 15} + Vec2{-std::sin(kPi / 4), std::cos(kPi / 4)} * 15.0, {30, 30});
    a2.id = 3;
    a2.source = 13;
    Primitive tail = Primitive::line({30, 30}, {30, 60});
    tail.id = 4;
    tail.source = 14;
    std::vector<Primitive> g{lead, a1, a2, tail};
    std::vector<Constraint> c{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start),
                              cons(ConstraintType::Tangent, 1, PointRef::End, 2, PointRef::Start),
                              cons(ConstraintType::Coincident, 2, PointRef::End, 3, PointRef::Start),
                              cons(ConstraintType::Tangent, 2, PointRef::End, 3, PointRef::Start),
                              cons(ConstraintType::Coincident, 4, PointRef::Start, 3, PointRef::End)};
    CHECK(isChain(g, c, {3, 2}));
    CHECK(!isChain(g, c, {1, 3}));  // not joined to each other
    // Drawn order doesn't matter.
    const auto id = chainToSpline(g, c, {3, 2}, {}, 0.1);
    CHECK(id.has_value());
    if (!id) return;
    CHECK_EQ(g.size(), static_cast<std::size_t>(3));
    const Primitive* s = nullptr;
    for (const auto& p : g)
        if (p.id == *id) s = &p;
    CHECK(s && s->kind == PrimitiveKind::Spline);
    if (!s) return;
    CHECK(s->from(12) && s->from(13));
    CHECK(distanceTo(*s, pointAt(a1, 0.5)) < 0.3);  // follows the arcs it replaced
    CHECK(distanceTo(*s, pointAt(a2, 0.5)) < 0.3);
    // Still joined to the lead-in (and tangent to it) and to the tail.
    int joins = 0, tangents = 0;
    for (const auto& k : c) {
        CHECK(constraintError(g, k) < 1e-6);
        joins += k.type == ConstraintType::Coincident ? 1 : 0;
        tangents += k.type == ConstraintType::Tangent ? 1 : 0;
    }
    CHECK_EQ(joins, 2);
    CHECK_EQ(tangents, 1);
}

TEST(Spline, SavesAndLoadsAsVersion3) {
    Document doc;
    Stroke st;
    st.points.resize(2);
    st.points[1].pos = {10, 0};
    const StrokeId sid = doc.add(st);
    Primitive s = Primitive::spline({{0, 0}, {5, 5}, {10, -5}, {15, 0}, {20, 3}});
    s.id = 7;
    s.source = sid;
    Primitive loop = Primitive::spline({{0, 0}, {10, 0}, {10, 10}, {0, 10}}, true);
    loop.id = 8;
    doc.setGeometry({s, loop}, {});
    const std::string text = saveToString(doc);
    CHECK(text.find("\"version\": 3") != std::string::npos || text.find("\"version\":3") != std::string::npos);
    CHECK(text.find("\"knots\"") != std::string::npos);
    const Document back = loadFromString(text);
    CHECK_EQ(back.geometry().size(), static_cast<std::size_t>(2));
    CHECK(back.geometry()[0] == doc.geometry()[0]);
    CHECK(back.geometry()[1].closed);
    CHECK_EQ(back.geometry()[1].ctrl.size(), static_cast<std::size_t>(4));
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":3,"strokes":[],
        "geometry":[{"type":"spline","control":[[0,0],[1,1]]}]})"), SketchFormatError);
}

TEST(Spline, HitTestAndHandles) {
    Primitive s = Primitive::spline({{0, 0}, {10, 10}, {20, -10}, {30, 0}});
    s.id = 3;
    const std::vector<Primitive> g{s};
    const Vec2 onIt = pointAt(s, 0.4);
    CHECK(distanceTo(s, onIt) < 0.05);
    CHECK_EQ(*hitPrimitive(g, onIt + Vec2{0.5, 0}, 2.0), static_cast<PrimitiveId>(3));
    CHECK(!hitPrimitive(g, {15, 30}, 2.0).has_value());
    // Selected: its ends and its two inner control points.
    const auto hs = visibleHandles(g, 3);
    CHECK_EQ(hs.size(), static_cast<std::size_t>(4));
    const auto h = hitHandle(g, {10.5, 10.5}, 2.0, 3);
    CHECK(h.has_value() && h->kind == HandleKind::Control && h->index == 1);
}

TEST(Spline, ControlPointDragIsOneUndoStep) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    Primitive s = Primitive::spline({{0, 0}, {10, 10}, {20, -10}, {30, 0}});
    s.id = 3;
    doc.setGeometry({s}, {});
    ink.setTool(Tool::Select);
    double t = 0;
    tap(ink, pointAt(s, 0.5), t);
    CHECK_EQ(ink.selectedPrimitive(), static_cast<PrimitiveId>(3));
    ink.handle(ev(PenAction::Down, {10.2, 10.2}, t));
    CHECK(ink.dragging());
    for (int i = 1; i <= 5; ++i) ink.handle(ev(PenAction::Move, Vec2{10.2, 10.2 + 2.0 * i}, t));
    ink.handle(ev(PenAction::Up, {10.2, 20.2}, t));
    CHECK_NEAR(doc.findPrimitive(3)->ctrl[1].y, 20.0, 1e-6);
    CHECK_NEAR(doc.findPrimitive(3)->ctrl[0].x, 0.0, 1e-9);  // the rest stays
    CHECK(ink.undo());
    CHECK_NEAR(doc.findPrimitive(3)->ctrl[1].y, 10.0, 1e-9);
}

TEST(Spline, TapCyclesTheSelectedPieceAndLassoJoinsPieces) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    double t = 0;
    // A gentle curve drawn freehand: Clean up makes lines and arcs only.
    draw(ink, PathBuilder({0, 0}, 0.1).arc({0, 40}, 60).stroke(), t);
    ink.cleanUp();
    for (const auto& p : doc.geometry()) CHECK(p.kind != PrimitiveKind::Spline);
    ink.setTool(Tool::Select);
    const PrimitiveId id = doc.geometry()[0].id;
    const Vec2 on = pointAt(doc.geometry()[0], 0.3);  // away from its middle handle
    tap(ink, on, t);
    CHECK_EQ(ink.selectedPrimitive(), id);
    const ShapeKind expect = ink.nextShapeOfSelected();
    tap(ink, on, t);  // a second tap steps the shape on
    CHECK(shapeOf(*doc.findPrimitive(id)) == expect);
    CHECK(ink.undo());

    // Lasso two joined pieces and make them one spline.
    Document d2;
    UndoStack u2;
    InkController k2(d2, u2);
    Primitive a = Primitive::line({0, 0}, {20, 0});
    a.id = 1;
    Primitive b = Primitive::arcThrough({20, 0}, Vec2{20, 10} + Vec2{std::sin(kPi / 4), -std::cos(kPi / 4)} * 10.0, {30, 10});
    b.id = 2;
    d2.setGeometry({a, b}, {cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start)});
    k2.setTool(Tool::Select);
    std::vector<Vec2> lasso{{-5, -5}, {40, -5}, {40, 20}, {-5, 20}, {-5, -5}};
    k2.handle(ev(PenAction::Down, lasso[0], t));
    for (std::size_t i = 1; i < lasso.size(); ++i) k2.handle(ev(PenAction::Move, lasso[i], t));
    k2.handle(ev(PenAction::Up, lasso.back(), t));
    CHECK_EQ(k2.selectedPieces().size(), static_cast<std::size_t>(2));
    CHECK(k2.canConvertToSpline());
    CHECK(k2.convertSelectedToSpline());
    CHECK_EQ(d2.geometry().size(), static_cast<std::size_t>(1));
    CHECK_EQ(d2.geometry()[0].kind, PrimitiveKind::Spline);
    CHECK(k2.undo());
    CHECK_EQ(d2.geometry().size(), static_cast<std::size_t>(2));
}
