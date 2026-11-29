// Snapping while dragging, and adding / deleting spline control points.
#include <cmath>

#include "pensketch/edit.h"
#include "pensketch/ink_controller.h"
#include "testing.h"

using namespace pensketch;

namespace {

Primitive line(PrimitiveId id, Vec2 a, Vec2 b) {
    Primitive p = Primitive::line(a, b);
    p.id = id;
    return p;
}

Primitive circle(PrimitiveId id, Vec2 c, double r) {
    Primitive p = Primitive::circle(c, r);
    p.id = id;
    return p;
}

PenEvent ev(PenAction a, Vec2 p, double& t, std::uint32_t buttons = 0) {
    PenEvent e;
    e.action = a;
    e.kind = PointerKind::Pen;
    e.pointerId = 1;
    e.pos = p;
    e.timeMs = (t += 4);
    e.pressure = 0.6;
    e.hasPressure = true;
    e.buttons = buttons;
    return e;
}

void drag(InkController& ink, Vec2 from, Vec2 to, double& t, std::uint32_t buttons = 0) {
    ink.handle(ev(PenAction::Down, from, t, buttons));
    for (int i = 1; i <= 8; ++i) ink.handle(ev(PenAction::Move, lerp(from, to, i / 8.0), t, buttons));
    ink.handle(ev(PenAction::Up, to, t, buttons));
}

void tap(InkController& ink, Vec2 p, double& t) {
    ink.handle(ev(PenAction::Down, p, t));
    ink.handle(ev(PenAction::Up, p, t));
}

struct Rig {
    Document doc;
    UndoStack undo;
    InkController ink{doc, undo};
    double t = 0;
    explicit Rig(std::vector<Primitive> g, std::vector<Constraint> c = {}) {
        doc.setGeometry(std::move(g), std::move(c));
        ink.setTool(Tool::Select);
        ink.handleRadiusMm = 2.0;
        ink.cont.snapMm = 3.0;
    }
};

}  // namespace

TEST(Snap, PointsBeatAlignmentWhichBeatsCurves) {
    const std::vector<Primitive> g{line(1, {0, 0}, {40, 0}), circle(2, {100, 50}, 10)};
    // Near an end.
    auto s = findSnap(g, {41, 1}, 3.0, {});
    CHECK(s && s->kind == SnapKind::End && s->id == 1 && s->ref == PointRef::End);
    // Near a circle's centre.
    s = findSnap(g, {101, 49}, 3.0, {});
    CHECK(s && s->kind == SnapKind::Centre && s->id == 2);
    // Near a line's middle (and nothing better).
    s = findSnap(g, {20.5, 1}, 3.0, {});
    CHECK(s && s->kind == SnapKind::Midpoint);
    // Lined up with the circle's centre (x), far from any point.
    s = findSnap(g, {101.5, 20}, 3.0, {});
    CHECK(s && s->kind == SnapKind::Align && s->alignX.has_value());
    CHECK_NEAR(s->pos.x, 100.0, 1e-12);
    CHECK_NEAR(s->pos.y, 20.0, 1e-12);
    // On the circle, not lined up with anything.
    s = findSnap(g, {107.7 + 1.0, 57.7 + 1.0}, 3.0, {});
    CHECK(s && s->kind == SnapKind::OnCurve && s->id == 2);
    CHECK(distanceTo(g[1], s->pos) < 0.01);
    // Excluded pieces are not targets; nothing near: no snap.
    CHECK(!findSnap(g, {41, 1}, 3.0, {1}) || findSnap(g, {41, 1}, 3.0, {1})->id != 1);
    CHECK(!findSnap(g, {60, 30}, 3.0, {}).has_value());
}

TEST(Snap, CircleCentreOntoAnotherCentreMakesThemConcentric) {
    Rig r({circle(1, {0, 0}, 10), circle(2, {50, 0}, 5)});
    // Select the small circle, then drag its centre to near the big one's.
    tap(r.ink, {55, 0}, r.t);
    CHECK_EQ(r.ink.selectedPrimitive(), static_cast<PrimitiveId>(2));
    drag(r.ink, {50, 0}, {1.5, -1.2}, r.t);
    const Primitive* c2 = r.doc.findPrimitive(2);
    CHECK_NEAR(c2->centre.x, 0.0, 1e-9);  // snapped exactly
    CHECK_NEAR(c2->centre.y, 0.0, 1e-9);
    CHECK_EQ(r.doc.constraints().size(), static_cast<std::size_t>(1));
    CHECK_EQ(r.doc.constraints()[0].type, ConstraintType::Concentric);
    // One undo takes the move and the constraint away together.
    CHECK(r.ink.undo());
    CHECK(r.doc.constraints().empty());
    CHECK_NEAR(r.doc.findPrimitive(2)->centre.x, 50.0, 1e-9);
}

TEST(Snap, CircleCentreOntoALineEndIsJoinedThere) {
    Rig r({line(1, {0, 0}, {40, 0}), circle(2, {60, 20}, 5)});
    tap(r.ink, {65, 20}, r.t);
    drag(r.ink, {60, 20}, {41.2, 0.8}, r.t);
    CHECK_NEAR(r.doc.findPrimitive(2)->centre.x, 40.0, 1e-9);
    CHECK_EQ(r.doc.constraints().size(), static_cast<std::size_t>(1));
    const Constraint& c = r.doc.constraints()[0];
    CHECK_EQ(c.type, ConstraintType::Coincident);
    CHECK(c.r1 == PointRef::Centre && c.r2 == PointRef::End);
    CHECK(constraintError(r.doc.geometry(), c) < 1e-9);
}

TEST(Snap, EndOntoEndIsCoincident) {
    Rig r({line(1, {0, 0}, {40, 0}), line(2, {0, 30}, {30, 30})});
    drag(r.ink, {30, 30}, {41, 1.5}, r.t);
    const Primitive* l2 = r.doc.findPrimitive(2);
    CHECK_NEAR(l2->b.x, 40.0, 1e-9);
    CHECK_NEAR(l2->b.y, 0.0, 1e-9);
    CHECK_EQ(r.doc.constraints().size(), static_cast<std::size_t>(1));
    CHECK_EQ(r.doc.constraints()[0].type, ConstraintType::Coincident);
}

TEST(Snap, AlignmentPositionsWithoutAConstraint) {
    Rig r({line(1, {0, 0}, {40, 0}), line(2, {100, 30}, {130, 30})});
    drag(r.ink, {100, 30}, {39, 60}, r.t);  // lines up under the first line's end
    const Primitive* l2 = r.doc.findPrimitive(2);
    CHECK_NEAR(l2->a.x, 40.0, 1e-9);
    CHECK_NEAR(l2->a.y, 60.0, 1e-9);
    CHECK(r.doc.constraints().empty());
}

TEST(Snap, OffInOptionsTheBarrelButtonDoesntChangeIt) {
    Rig r({line(1, {0, 0}, {40, 0}), line(2, {0, 30}, {30, 30})});
    r.ink.snapDrag = false;
    drag(r.ink, {30, 30}, {41, 1.5}, r.t);
    CHECK_NEAR(r.doc.findPrimitive(2)->b.x, 41.0, 1e-9);
    CHECK(r.doc.constraints().empty());
    r.ink.undo();
    r.ink.snapDrag = true;
    drag(r.ink, {30, 30}, {41, 1.5}, r.t, kButtonBarrel);  // the barrel button means Select now, not "no snap"
    CHECK_NEAR(r.doc.findPrimitive(2)->b.x, 40.0, 1e-9);
    CHECK(!r.doc.constraints().empty());
}

TEST(Snap, ADraggedPieceNeverSnapsToItselfOrItsJoinedNeighbours) {
    // An L: dragging the corner must not snap to the corner (it moves with it).
    std::vector<Primitive> g{line(1, {0, 0}, {40, 0}), line(2, {40, 0}, {40, 30})};
    Constraint c;
    c.id = 1;
    c.type = ConstraintType::Coincident;
    c.p1 = 1;
    c.r1 = PointRef::End;
    c.p2 = 2;
    c.r2 = PointRef::Start;
    DragSession d(g, {c}, Handle{1, HandleKind::End, {40, 0}}, {40, 0});
    d.setSnap(3.0, true);
    d.moveTo({41, 1});
    CHECK(!d.snap() || (d.snap()->id != 1 && d.snap()->id != 2));
}

TEST(Snap, ALineMovedByItsMiddleSnapsAnEnd) {
    std::vector<Primitive> g{line(1, {0, 0}, {20, 0}), line(2, {50, 40}, {70, 40})};
    DragSession d(g, {}, Handle{2, HandleKind::Middle, {60, 40}}, {60, 40});
    d.setSnap(3.0, true);
    d.moveTo({31.5, 1.0});  // its start would land near the first line's end
    const Primitive& moved = d.geometry()[1];
    CHECK_NEAR(moved.a.x, 20.0, 1e-9);
    CHECK_NEAR(moved.a.y, 0.0, 1e-9);
    CHECK_NEAR(moved.b.x, 40.0, 1e-9);  // still 20 long
    const auto k = d.snapConstraint();
    CHECK(k && k->type == ConstraintType::Coincident && k->r1 == PointRef::Start && k->r2 == PointRef::End);
}

TEST(SplinePoints, DeleteAndAdd) {
    Primitive s = Primitive::spline({{0, 0}, {10, 10}, {20, -5}, {30, 10}, {40, 0}, {50, 5}});
    s.id = 1;
    std::vector<Primitive> g{s};
    CHECK(!canRemoveControlPoint(g[0], 0));   // an end: it's a join
    CHECK(!canRemoveControlPoint(g[0], 5));
    CHECK(canRemoveControlPoint(g[0], 2));
    CHECK(removeControlPoint(g, 1, 2));
    CHECK_EQ(g[0].ctrl.size(), static_cast<std::size_t>(5));
    CHECK_NEAR(g[0].ctrl.front().x, 0.0, 1e-9);  // ends kept
    CHECK_NEAR(g[0].ctrl.back().x, 50.0, 1e-9);
    CHECK(removeControlPoint(g, 1, 2));
    CHECK_EQ(g[0].ctrl.size(), static_cast<std::size_t>(4));
    CHECK(!removeControlPoint(g, 1, 1));  // a cubic needs at least 4
    // Adding keeps the shape.
    const Primitive before = g[0];
    CHECK(addControlPoint(g, 1));
    CHECK_EQ(g[0].ctrl.size(), static_cast<std::size_t>(5));
    double worst = 0;
    for (int i = 0; i <= 50; ++i) worst = std::max(worst, distanceTo(g[0], pointAt(before, i / 50.0)));
    CHECK(worst < 0.02);
    CHECK_NEAR(g[0].b.x, 50.0, 1e-9);
}

TEST(SplinePoints, PickAPointThenDeleteItWithUndo) {
    Primitive s = Primitive::spline({{0, 0}, {10, 10}, {20, -5}, {30, 10}, {40, 0}});
    s.id = 1;
    Rig r({s});
    r.ink.snapDrag = false;
    tap(r.ink, pointAt(s, 0.3), r.t);  // select the spline
    CHECK_EQ(r.ink.selectedPrimitive(), static_cast<PrimitiveId>(1));
    CHECK(!r.ink.canDeleteControlPoint());
    tap(r.ink, {20.3, -5.2}, r.t);  // pick its middle control point
    CHECK_EQ(r.ink.activeControl(), 2);
    CHECK(r.ink.canDeleteControlPoint());
    CHECK(r.ink.deleteControlPoint());
    CHECK_EQ(r.doc.findPrimitive(1)->ctrl.size(), static_cast<std::size_t>(4));
    CHECK_EQ(r.ink.activeControl(), -1);
    CHECK(r.ink.undo());
    CHECK_EQ(r.doc.findPrimitive(1)->ctrl.size(), static_cast<std::size_t>(5));
    CHECK(r.ink.addControlPoint());
    CHECK_EQ(r.doc.findPrimitive(1)->ctrl.size(), static_cast<std::size_t>(6));
}
