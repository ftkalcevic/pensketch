// Splines straight from the ink: "To spline" on a cleaned-up piece goes back
// to the stroke's ink as one spline; "Spline" fits strokes directly (one per
// stroke, joined across strokes that meet, closed when the stroke closes);
// the file keeps them; and pieces with no ink fall back to the old fit.
#include <cmath>

#include "pensketch/ink_controller.h"
#include "pensketch/sketch_io.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;

namespace {

// A free-form wiggle: something Clean up turns into several arcs and lines.
Stroke wiggle(Vec2 at, double wobble = 0.15) {
    PathBuilder b(at, wobble, 0.5);
    b.lineTo(at + Vec2{20, 0}).arc(at + Vec2{20, -10}, 180).arc(at + Vec2{20, -30}, -180).lineTo(at + Vec2{-5, -40});
    return b.stroke();
}

// Furthest a spline gets from the ink (both ways round: the spline from the
// ink, and the ink from the spline).
double deviation(const Primitive& s, const std::vector<StrokePoint>& ink) {
    std::vector<Vec2> poly = toPolyline(s, 0.2);
    double worst = 0;
    for (const auto& p : ink) {
        double best = 1e9;
        for (std::size_t i = 0; i + 1 < poly.size(); ++i) best = std::min(best, distancePointSegment(p.pos, poly[i], poly[i + 1]));
        worst = std::max(worst, best);
    }
    for (Vec2 q : poly) {
        double best = 1e9;
        for (std::size_t i = 0; i + 1 < ink.size(); ++i)
            best = std::min(best, distancePointSegment(q, ink[i].pos, ink[i + 1].pos));
        worst = std::max(worst, best);
    }
    return worst;
}

int countKind(const Document& d, PrimitiveKind k) {
    int n = 0;
    for (const auto& p : d.geometry()) n += p.kind == k ? 1 : 0;
    return n;
}

}  // namespace

TEST(InkSpline, ToSplineGoesBackToTheWholeStrokesInk) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    const Stroke s = wiggle({10, 60});
    const StrokeId sid = doc.add(s);
    CHECK(ink.cleanUp() >= 3);  // lines and arcs
    const std::size_t pieces = doc.geometry().size();
    CHECK(pieces >= 3);
    // Pick one piece in the middle and make it a spline: the whole stroke becomes one.
    ink.setTool(Tool::Select);
    ink.selectPrimitive(doc.geometry()[1].id);
    CHECK(ink.setSelectedShape(ShapeKind::Spline));
    CHECK_EQ(doc.geometry().size(), std::size_t(1));
    const Primitive& sp = doc.geometry()[0];
    CHECK(sp.kind == PrimitiveKind::Spline);
    CHECK(sp.from(sid));
    CHECK(!sp.closed);
    CHECK(deviation(sp, doc.find(sid)->points) < 0.8);  // the ink itself wobbles about 0.2 mm
    // Ends on the ink's ends.
    CHECK(distance(sp.a, s.points.front().pos) < 0.6);
    CHECK(distance(sp.b, s.points.back().pos) < 0.6);
    // One undo step brings the pieces back.
    CHECK(ink.undo());
    CHECK_EQ(doc.geometry().size(), pieces);
}

TEST(InkSpline, ToSplineKeepsJoinsToItsNeighbours) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    const StrokeId sid = doc.add(wiggle({10, 60}, 0.0));
    ink.cleanUp();
    // A line of its own (no ink) joined to the wiggle's first piece's start.
    std::vector<Primitive> g = doc.geometry();
    std::vector<Constraint> c = doc.constraints();
    const Primitive* first = nullptr;
    for (const auto& p : g)
        if (p.from(sid) && (!first || p.a.y > first->a.y + 1e-9)) first = &p;  // the top end
    CHECK(first != nullptr);
    if (!first) return;
    const Vec2 joint = first->a;
    const PrimitiveId firstId = first->id;
    Primitive line = Primitive::line(joint + Vec2{0, 30}, joint);
    line.id = 900;
    g.push_back(line);
    Constraint k;
    k.id = 901;
    k.type = ConstraintType::Coincident;
    k.p1 = 900;
    k.r1 = PointRef::End;
    k.p2 = firstId;
    k.r2 = PointRef::Start;
    c.push_back(k);
    doc.setGeometry(g, c);
    PrimitiveId piece = 0;
    for (const auto& p : doc.geometry())
        if (p.from(sid) && p.kind == PrimitiveKind::Arc) piece = p.id;
    CHECK(piece != 0);
    ink.setTool(Tool::Select);
    ink.selectPrimitive(piece);
    CHECK(ink.setSelectedShape(ShapeKind::Spline));
    CHECK_EQ(countKind(doc, PrimitiveKind::Spline), 1);
    CHECK(doc.findPrimitive(900) != nullptr);
    bool joined = false;
    for (const auto& cc : doc.constraints())
        if (cc.type == ConstraintType::Coincident && cc.involves(900)) joined = true;
    CHECK(joined);
    // The spline's start stays on the line's end.
    for (const auto& p : doc.geometry())
        if (p.kind == PrimitiveKind::Spline) CHECK(distance(p.a, doc.findPrimitive(900)->b) < 0.05);
}

TEST(InkSpline, SplineButtonFitsStrokesDirectly) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    const StrokeId a = doc.add(wiggle({10, 60}));
    // A closed blob.
    const StrokeId b = doc.add(testhelp::circleStroke({100, 40}, 12, 0.2));
    // Two strokes drawn end to end: one spline.
    PathBuilder p1({0, 120}, 0.1, 0.5);
    p1.lineTo({20, 125}).lineTo({35, 118});
    PathBuilder p2({35.5, 118.3}, 0.1, 0.5);
    p2.lineTo({50, 130}).lineTo({70, 122});
    const StrokeId c1 = doc.add(p1.stroke());
    const StrokeId c2 = doc.add(p2.stroke());
    CHECK_EQ(ink.inkToSplines(), 3);
    CHECK(doc.geometry().empty());  // only a preview so far
    CHECK_EQ(ink.pendingSplines().size(), std::size_t(3));
    CHECK_EQ(ink.acceptPendingSplines(), 3);
    CHECK_EQ(countKind(doc, PrimitiveKind::Spline), 3);
    CHECK(ink.pendingSplines().empty());
    for (const auto& sp : doc.geometry()) {
        if (sp.from(a)) {
            CHECK(!sp.closed);
            CHECK(deviation(sp, doc.find(a)->points) < 0.8);
        }
        if (sp.from(b)) {
            CHECK(sp.closed);
            CHECK(deviation(sp, doc.find(b)->points) < 0.8);
        }
        if (sp.from(c1)) {
            CHECK(sp.from(c2));  // joined across the two strokes
            CHECK(!sp.closed);
            CHECK(distance(sp.a, {0, 120}) < 0.6);
            CHECK(distance(sp.b, {70, 122}) < 0.6);
        }
    }
    // Erasing a stroke takes its spline with it; undo brings it back.
    CHECK(ink.undo());
    CHECK(doc.geometry().empty());
    // Esc drops a preview.
    ink.inkToSplines();
    ink.dismissSuggestions();
    CHECK(ink.pendingSplines().empty());
    CHECK(doc.geometry().empty());
}

TEST(InkSpline, InkAsSplineAndReplacingCleanedUpPieces) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    const StrokeId s = doc.add(wiggle({10, 60}));
    ink.cleanUp();
    CHECK(doc.geometry().size() >= 3);
    // Selected strokes are fitted again, as one spline, replacing their pieces.
    ink.selectAll();
    CHECK_EQ(ink.inkToSplines(), 1);
    ink.acceptPendingSplines();
    CHECK_EQ(doc.geometry().size(), std::size_t(1));
    CHECK(doc.geometry()[0].from(s));
    CHECK(doc.constraints().empty());
}

TEST(InkSpline, SplinesRoundTripAndFallBackWithoutInk) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    doc.add(wiggle({10, 60}));
    ink.inkToSplines();
    ink.acceptPendingSplines();
    const Document back = loadFromString(saveToString(doc));
    CHECK_EQ(back.geometry().size(), std::size_t(1));
    const Primitive& a = doc.geometry()[0];
    const Primitive& b = back.geometry()[0];
    CHECK(b.kind == PrimitiveKind::Spline);
    CHECK_EQ(b.ctrl.size(), a.ctrl.size());
    for (std::size_t i = 0; i < a.ctrl.size(); ++i) CHECK(distance(a.ctrl[i], b.ctrl[i]) < 1e-3);
    CHECK_EQ(b.source, a.source);
    // A piece with no ink (made without a stroke): To spline fits the piece itself.
    Document plain;
    UndoStack u2;
    InkController ink2(plain, u2);
    Primitive arc = Primitive::arcThrough({0, 0}, {10, 8}, {20, 0});
    plain.setGeometry({arc}, {});
    ink2.setTool(Tool::Select);
    ink2.selectPrimitive(plain.geometry()[0].id);
    CHECK(ink2.setSelectedShape(ShapeKind::Spline));
    CHECK(plain.geometry()[0].kind == PrimitiveKind::Spline);
    CHECK(distance(plain.geometry()[0].a, {0, 0}) < 1e-6);
    CHECK(distance(plain.geometry()[0].b, {20, 0}) < 1e-6);
}

