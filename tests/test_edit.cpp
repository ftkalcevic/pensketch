// Editing fitted geometry: handles, drags with a live solve, merge, line <-> arc,
// deleting pieces and constraints, through the ink controller as well.
#include <cmath>

#include "pensketch/action_bar.h"
#include "pensketch/edit.h"
#include "pensketch/ink_controller.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;

namespace {

Constraint cons(ConstraintType t, PrimitiveId p1, PointRef r1 = PointRef::Start, PrimitiveId p2 = 0,
                PointRef r2 = PointRef::Start) {
    static ConstraintId next = 1000;
    Constraint c;
    c.id = next++;
    c.type = t;
    c.p1 = p1;
    c.r1 = r1;
    c.p2 = p2;
    c.r2 = r2;
    return c;
}

Primitive line(PrimitiveId id, Vec2 a, Vec2 b, StrokeId src = 0) {
    Primitive p = Primitive::line(a, b);
    p.id = id;
    p.source = src;
    return p;
}

// A 40 x 20 rectangle, drawn clockwise from the origin, fully constrained to
// stay a rectangle (joins, two horizontal, two vertical).
void rectangle(std::vector<Primitive>& g, std::vector<Constraint>& c) {
    g = {line(1, {0, 0}, {40, 0}), line(2, {40, 0}, {40, 20}), line(3, {40, 20}, {0, 20}), line(4, {0, 20}, {0, 0})};
    c.clear();
    for (PrimitiveId i = 1; i <= 4; ++i)
        c.push_back(cons(ConstraintType::Coincident, i, PointRef::End, i % 4 + 1, PointRef::Start));
    c.push_back(cons(ConstraintType::Horizontal, 1));
    c.push_back(cons(ConstraintType::Horizontal, 3));
    c.push_back(cons(ConstraintType::Vertical, 2));
    c.push_back(cons(ConstraintType::Vertical, 4));
}

const Primitive& byId(const std::vector<Primitive>& g, PrimitiveId id) {
    for (const auto& p : g)
        if (p.id == id) return p;
    return g.front();
}

void allHold(const std::vector<Primitive>& g, const std::vector<Constraint>& c, double tol = 1e-4) {
    for (const auto& k : c) CHECK(constraintError(g, k) < tol);
}

PenEvent ev(PenAction a, Vec2 p, double& t, PointerKind k = PointerKind::Pen) {
    PenEvent e;
    e.action = a;
    e.kind = k;
    e.pointerId = 1;
    e.pos = p;
    e.timeMs = (t += 4);
    e.pressure = 0.6;
    e.hasPressure = k == PointerKind::Pen;
    return e;
}

void drag(InkController& ink, Vec2 from, Vec2 to, double& t, PointerKind k = PointerKind::Pen) {
    ink.handle(ev(PenAction::Down, from, t, k));
    for (int i = 1; i <= 10; ++i) ink.handle(ev(PenAction::Move, lerp(from, to, i / 10.0), t, k));
    ink.handle(ev(PenAction::Up, to, t, k));
}

void tap(InkController& ink, Vec2 p, double& t) {
    ink.handle(ev(PenAction::Down, p, t));
    ink.handle(ev(PenAction::Up, p, t));
}

void draw(InkController& ink, const Stroke& s, double& t) {
    for (std::size_t i = 0; i < s.points.size(); ++i)
        ink.handle(ev(i == 0 ? PenAction::Down : i + 1 == s.points.size() ? PenAction::Up : PenAction::Move,
                      s.points[i].pos, t));
}

}  // namespace

TEST(Edit, HandlesAndHitTesting) {
    std::vector<Primitive> g;
    std::vector<Constraint> c;
    rectangle(g, c);
    Primitive circle = Primitive::circle({100, 0}, 10);
    circle.id = 9;
    g.push_back(circle);
    // Ends of every line; middle only for the selected one; circles only when selected.
    CHECK_EQ(visibleHandles(g, 0).size(), static_cast<std::size_t>(8));
    CHECK_EQ(visibleHandles(g, 2).size(), static_cast<std::size_t>(9));
    CHECK_EQ(visibleHandles(g, 9).size(), static_cast<std::size_t>(10));
    auto h = hitHandle(g, {40.5, 0.5}, 2.0, 2);
    CHECK(h.has_value() && h->id == 2 && h->kind == HandleKind::Start);  // the selected piece's end wins at a corner
    CHECK(!hitHandle(g, {20, 0.5}, 2.0, 0).has_value());                // middles only on the selected piece
    CHECK(hitHandle(g, {20, 0.5}, 2.0, 1)->kind == HandleKind::Middle);
    CHECK_EQ(*hitPrimitive(g, {20, 1}, 2.0), static_cast<PrimitiveId>(1));
    CHECK(!hitPrimitive(g, {20, 10}, 2.0).has_value());
    CHECK_EQ(shapeConstraints(c, 3).size(), c.size());
}

TEST(Edit, DraggingACornerKeepsARectangleRectangular) {
    std::vector<Primitive> g;
    std::vector<Constraint> c;
    rectangle(g, c);
    DragSession d(g, c, Handle{1, HandleKind::End, {40, 0}}, {40.4, 0.3});
    d.moveTo({45.4, -2.7});
    d.moveTo({50.4, -4.7});  // the handle keeps its offset from the pointer
    const SolveResult r = d.finish();
    CHECK(r.converged);
    const auto& out = d.geometry();
    CHECK_NEAR(byId(out, 1).b.x, 50.0, 1e-4);
    CHECK_NEAR(byId(out, 1).b.y, -5.0, 1e-4);
    allHold(out, c);
    CHECK_NEAR(byId(out, 2).a.x, byId(out, 2).b.x, 1e-4);  // right side still vertical
    CHECK_NEAR(byId(out, 3).a.y, byId(out, 3).b.y, 1e-4);  // bottom still horizontal
}

TEST(Edit, DraggingALineMovesItAndNeighboursFollow) {
    std::vector<Primitive> g;
    std::vector<Constraint> c;
    rectangle(g, c);
    DragSession d(g, c, Handle{2, HandleKind::Middle, {40, 10}}, {40, 10});
    d.moveTo({55, 10});
    d.finish();
    const auto& out = d.geometry();
    CHECK_NEAR(byId(out, 2).a.x, 55.0, 1e-4);
    CHECK_NEAR(byId(out, 2).b.x, 55.0, 1e-4);
    CHECK_NEAR(byId(out, 1).b.x, 55.0, 1e-4);  // top and bottom stretch
    CHECK_NEAR(byId(out, 3).a.x, 55.0, 1e-4);
    CHECK_NEAR(byId(out, 4).a.x, 0.0, 1e-3);   // the far side stays
    allHold(out, c);
}

TEST(Edit, DraggingAnArcMiddleChangesItsRadiusKeepingItsEnds) {
    Primitive arc = Primitive::arcThrough({0, 0}, {10, -5}, {20, 0});
    arc.id = 1;
    std::vector<Primitive> g{arc, line(2, {20, 0}, {40, 0})};
    std::vector<Constraint> c{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start)};
    const double before = arc.radius;
    DragSession d(g, c, Handle{1, HandleKind::Middle, pointAt(arc, 0.5)}, pointAt(arc, 0.5));
    d.moveTo({10, -9});
    d.finish();
    const Primitive& out = byId(d.geometry(), 1);
    CHECK_EQ(out.kind, PrimitiveKind::Arc);
    CHECK(out.radius < before);  // bowed further: tighter
    CHECK_NEAR(out.a.x, 0.0, 1e-4);
    CHECK_NEAR(out.b.x, 20.0, 1e-4);
    CHECK(distanceTo(out, {10, -9}) < 1e-3);
    allHold(d.geometry(), c);
}

TEST(Edit, CircleRimAndCentre) {
    Primitive circle = Primitive::circle({0, 0}, 10);
    circle.id = 1;
    DragSession rim({circle}, {}, Handle{1, HandleKind::Rim, {10, 0}}, {10, 0});
    rim.moveTo({15, 0});
    CHECK_NEAR(rim.geometry()[0].radius, 15.0, 1e-9);
    DragSession move({circle}, {}, Handle{1, HandleKind::Centre, {0, 0}}, {0, 0});
    move.moveTo({5, 7});
    CHECK_NEAR(move.geometry()[0].centre.x, 5.0, 1e-9);
    CHECK_NEAR(move.geometry()[0].radius, 10.0, 1e-9);
}

TEST(Edit, MergeCollinearLinesCarriesConstraintsOver) {
    std::vector<Primitive> g{line(1, {0, 0}, {20, 0}, 11), line(2, {20, 0}, {50, 0}, 12), line(3, {50, 0}, {50, 20}, 13)};
    std::vector<Constraint> c{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start),
                              cons(ConstraintType::Coincident, 2, PointRef::End, 3, PointRef::Start),
                              cons(ConstraintType::Parallel, 1, PointRef::Start, 2),
                              cons(ConstraintType::Horizontal, 2),
                              cons(ConstraintType::Perpendicular, 2, PointRef::Start, 3)};
    CHECK(mergeCandidate(g, c, 1).has_value());
    const auto m = mergeWithNeighbour(g, c, 1);
    CHECK(m.has_value() && *m == 1);
    CHECK_EQ(g.size(), static_cast<std::size_t>(2));
    const Primitive& p = byId(g, 1);
    CHECK_NEAR(p.a.x, 0.0, 1e-12);
    CHECK_NEAR(p.b.x, 50.0, 1e-12);
    CHECK(p.from(11) && p.from(12));  // erasing either stroke erases it
    bool coincidentToC = false, horizontal = false, perpendicular = false;
    for (const auto& k : c) {
        CHECK(!k.involves(2));
        CHECK(k.type != ConstraintType::Parallel);
        if (k.type == ConstraintType::Coincident && k.p1 == 1 && k.r1 == PointRef::End && k.p2 == 3) coincidentToC = true;
        horizontal |= k.type == ConstraintType::Horizontal && k.p1 == 1;
        perpendicular |= k.type == ConstraintType::Perpendicular && k.involves(1) && k.involves(3);
    }
    CHECK(coincidentToC && horizontal && perpendicular);
    allHold(g, c);
}

TEST(Edit, MergeRefusesCornersFoldsAndTees) {
    std::vector<Primitive> g{line(1, {0, 0}, {20, 0}), line(2, {20, 0}, {20, 30})};
    std::vector<Constraint> c{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start)};
    CHECK(!mergeCandidate(g, c, 1).has_value());  // a corner
    std::vector<Primitive> f{line(1, {0, 0}, {20, 0}), line(2, {20, 0}, {5, 0})};
    CHECK(!mergeCandidate(f, c, 1).has_value());  // doubles back
    std::vector<Primitive> t{line(1, {0, 0}, {20, 0}), line(2, {20, 0}, {40, 0}), line(3, {20, 0}, {20, 20})};
    std::vector<Constraint> tc{c[0], cons(ConstraintType::Coincident, 3, PointRef::Start, 1, PointRef::End)};
    CHECK(!mergeCandidate(t, tc, 1).has_value());  // a third piece meets there
}

TEST(Edit, MergeCoCircularArcs) {
    // Two quarter arcs of one circle (centre 0,0, radius 10) meeting at (0,10).
    Primitive a = Primitive::arcThrough({10, 0}, Vec2{std::cos(kPi / 4), std::sin(kPi / 4)} * 10.0, {0, 10});
    a.id = 1;
    Primitive b = Primitive::arcThrough({0, 10}, Vec2{-std::cos(kPi / 4), std::sin(kPi / 4)} * 10.0, {-10, 0});
    b.id = 2;
    std::vector<Primitive> g{a, b};
    std::vector<Constraint> c{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start)};
    CHECK(mergeWithNeighbour(g, c, 1).has_value());
    CHECK_EQ(g.size(), static_cast<std::size_t>(1));
    CHECK_NEAR(g[0].radius, 10.0, 1e-9);
    CHECK_NEAR(std::fabs(sweep(g[0])), kPi, 1e-9);  // a half circle
    CHECK(c.empty());
}

TEST(Edit, LineToArcFollowsTheInkAndBack) {
    std::vector<Primitive> g{line(1, {0, 0}, {40, 0}), line(2, {40, 0}, {40, 30})};
    std::vector<Constraint> c{cons(ConstraintType::Coincident, 1, PointRef::End, 2, PointRef::Start),
                              cons(ConstraintType::Horizontal, 1)};
    // Ink that bowed 6 mm below the chord (y down: +y).
    const Primitive bow = Primitive::arcThrough({0, 0}, {20, 6}, {40, 0});
    std::vector<Vec2> ink;
    for (int i = 0; i <= 40; ++i) ink.push_back(pointAt(bow, i / 40.0));
    CHECK(toggleLineArc(g, c, 1, ink));
    const Primitive& arc = byId(g, 1);
    CHECK_EQ(arc.kind, PrimitiveKind::Arc);
    CHECK_NEAR(arc.radius, bow.radius, 0.05);
    CHECK(distanceTo(arc, {20, 6}) < 0.05);
    CHECK_EQ(c.size(), static_cast<std::size_t>(1));  // horizontal dropped, the join kept
    CHECK_EQ(c[0].type, ConstraintType::Coincident);
    // With no ink: a gentle bow.
    std::vector<Primitive> g2{line(1, {0, 0}, {40, 0})};
    std::vector<Constraint> c2;
    CHECK(toggleLineArc(g2, c2, 1, {}));
    CHECK_EQ(g2[0].kind, PrimitiveKind::Arc);
    // And back to a line between the same ends.
    CHECK(toggleLineArc(g, c, 1, {}));
    CHECK_EQ(byId(g, 1).kind, PrimitiveKind::Line);
    CHECK_NEAR(byId(g, 1).b.x, 40.0, 1e-12);
}

TEST(Edit, ConstraintRemovalAndLabels) {
    std::vector<Primitive> g;
    std::vector<Constraint> c;
    rectangle(g, c);
    CHECK_EQ(removeConstraintsOn(c, 1), 1);  // its horizontal; joins stay
    CHECK_EQ(c.size(), static_cast<std::size_t>(7));
    const Constraint v = c.back();
    const Vec2 at = constraintLabelPos(g, v, 3.0);
    const auto hit = hitConstraintLabel(g, c, at + Vec2{0.5, 0}, 3.0, 2.0);
    CHECK(hit.has_value() && *hit == v.id);
    CHECK(removeConstraint(c, v.id));
    CHECK(!removeConstraint(c, v.id));
}

// ---- Through the ink controller ----

TEST(EditInk, PenDragIsOneUndoStep) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    std::vector<Primitive> g;
    std::vector<Constraint> c;
    rectangle(g, c);
    doc.setGeometry(g, c);
    ink.setTool(Tool::Select);
    ink.handleRadiusMm = 2.0;
    ink.snapDrag = false;  // this test is about the drag itself (snapping has its own tests)
    double t = 0;
    CHECK(ink.handleAt({40.5, 0.5}));
    drag(ink, {40.5, 0.5}, {48.5, -3.5}, t);
    CHECK(!ink.dragging());
    CHECK_NEAR(doc.findPrimitive(1)->b.x, 48.0, 1e-3);
    CHECK_NEAR(doc.findPrimitive(1)->b.y, -4.0, 1e-3);
    allHold(doc.geometry(), doc.constraints(), 1e-3);
    CHECK(ink.selectedPrimitive() != 0);
    CHECK(ink.undo());
    CHECK_NEAR(doc.findPrimitive(1)->b.x, 40.0, 1e-9);
    CHECK(ink.redo());
    CHECK_NEAR(doc.findPrimitive(1)->b.x, 48.0, 1e-3);
    // Outside the Select tool the pen draws, it doesn't drag.
    ink.setTool(Tool::Draw);
    CHECK(!ink.handleAt({40.5, 0.5}));
    CHECK(ink.handles().empty());
}

TEST(EditInk, FingerCanDragAHandleInSelect) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    std::vector<Primitive> g;
    std::vector<Constraint> c;
    rectangle(g, c);
    doc.setGeometry(g, c);
    ink.setTool(Tool::Select);
    CHECK(!ink.touchDraws);
    double t = 0;
    drag(ink, {0.3, 20.3}, {-5, 25}, t, PointerKind::Touch);
    CHECK_NEAR(doc.findPrimitive(4)->a.x, -5.3, 1e-3);
    // A finger elsewhere still does nothing to the ink (it pans in the app).
    drag(ink, {20, 10}, {30, 10}, t, PointerKind::Touch);
    CHECK(doc.empty());
}

TEST(EditInk, TapSelectsAPieceAndActionsWork) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    double t = 0;
    // Two strokes: a line, then one carried straight on (auto join makes it collinear).
    draw(ink, PathBuilder({0, 0}, 0.1).lineTo({40, 0}).stroke(), t);
    ink.cleanUp();
    draw(ink, PathBuilder({40.5, 0.4}, 0.1).lineTo({80, 1.5}).stroke(), t);
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(2));
    ink.setTool(Tool::Select);
    tap(ink, {20, 0.4}, t);
    const PrimitiveId first = ink.selectedPrimitive();
    CHECK(first != 0);
    CHECK(ink.canMergeSelected());
    CHECK(ink.mergeSelected());
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(1));
    CHECK(doc.isConverted(doc.strokes()[0].id) && doc.isConverted(doc.strokes()[1].id));
    CHECK(ink.undo());
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(2));
    CHECK(ink.redo());

    // Line -> arc follows the ink (straight ink: a gentle bow), and back.
    ink.selectPrimitive(doc.geometry()[0].id);
    CHECK(ink.toggleSelectedLineArc());
    CHECK_EQ(doc.geometry()[0].kind, PrimitiveKind::Arc);
    CHECK(ink.toggleSelectedLineArc());
    CHECK_EQ(doc.geometry()[0].kind, PrimitiveKind::Line);

    // Delete: the piece and both strokes it stood for go, as one undo step.
    CHECK(ink.deleteSelectedPrimitive());
    CHECK(doc.geometry().empty());
    CHECK(doc.empty());
    CHECK(ink.undo());
    CHECK_EQ(doc.size(), static_cast<std::size_t>(2));
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(1));
}

TEST(EditInk, TapOnAConstraintLabelDeletesIt) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    std::vector<Primitive> g;
    std::vector<Constraint> c;
    rectangle(g, c);
    doc.setGeometry(g, c);
    ink.setTool(Tool::Select);
    ink.constraintLabelsShown = true;
    ink.constraintLabelOffsetMm = 3.0;
    ink.constraintLabelRadiusMm = 2.0;
    const Constraint h = c[4];  // horizontal on line 1
    const Vec2 at = constraintLabelPos(g, h, 3.0);
    CHECK(ink.tappableAt(at));
    double t = 0;
    tap(ink, at, t);
    CHECK_EQ(doc.constraints().size(), c.size() - 1);
    CHECK(ink.undo());
    CHECK_EQ(doc.constraints().size(), c.size());
    // Hidden labels can't be tapped.
    ink.constraintLabelsShown = false;
    CHECK(!ink.tappableAt(at) || hitPrimitive(g, at, ink.handleRadiusMm).has_value());
}

TEST(ActionBarTest, SitsAboveThePieceOrBelowAndReleasesCommands) {
    ActionBar bar({{1, "Line/Arc", "a"}, {2, "Merge", "b"}, {3, "Delete", "c"}});
    Rect viewport;
    viewport.add({0, 100});
    viewport.add({800, 600});
    Rect piece;
    piece.add({300, 300});
    piece.add({400, 320});
    bar.layout(piece, 60, viewport);
    CHECK(bar.visible());
    CHECK(bar.box().maxY <= 300.0);              // above the piece
    CHECK_EQ(bar.buttonBoxes().size(), static_cast<std::size_t>(3));
    CHECK_NEAR(bar.buttonBoxes()[0].width(), 60.0, 1e-9);
    // Near the top of the page: it goes below instead.
    Rect high;
    high.add({300, 110});
    high.add({400, 120});
    bar.layout(high, 60, viewport);
    CHECK(bar.box().minY >= 120.0);
    // Press and release on the same button runs it; sliding off cancels.
    const Rect b1 = bar.buttonBoxes()[1];
    const Vec2 c1{0.5 * (b1.minX + b1.maxX), 0.5 * (b1.minY + b1.maxY)};
    bar.press(c1);
    auto cmd = bar.release(c1, [](int) { return RibbonButtonState{}; });
    CHECK(cmd.has_value() && *cmd == 2);
    // The app lays the bar out again on every paint, which happens between press and release.
    bar.press(c1);
    bar.layout(high, 60, viewport);
    cmd = bar.release(c1, [](int) { return RibbonButtonState{}; });
    CHECK(cmd.has_value() && *cmd == 2);
    bar.press(c1);
    CHECK(!bar.release({0, 0}, [](int) { return RibbonButtonState{}; }).has_value());
    // A greyed-out button does nothing.
    bar.press(c1);
    CHECK(!bar.release(c1, [](int) { RibbonButtonState s; s.enabled = false; return s; }).has_value());
    bar.hide();
    CHECK(!bar.visible());
}
