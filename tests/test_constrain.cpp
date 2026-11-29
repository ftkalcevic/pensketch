// More constraints: tangent (touching), parallel, perpendicular, equal and
// symmetric, applied on purpose (Constrain), snapped to while dragging, and
// suggested after a change; construction geometry.
#include <cmath>

#include "pensketch/edit.h"
#include "pensketch/ink_controller.h"
#include "pensketch/sketch_io.h"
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

Constraint cons(ConstraintType t, PrimitiveId p1, PrimitiveId p2 = 0) {
    static ConstraintId next = 9000;
    Constraint c;
    c.id = next++;
    c.type = t;
    c.p1 = p1;
    c.p2 = p2;
    return c;
}

double pointLine(Vec2 p, const Primitive& l) {
    return std::fabs(cross(normalized(l.b - l.a), p - l.a));
}

const Constraint* find(const Document& doc, ConstraintType t) {
    for (const auto& c : doc.constraints())
        if (c.type == t) return &c;
    return nullptr;
}

int count(const Document& doc, ConstraintType t) {
    int n = 0;
    for (const auto& c : doc.constraints()) n += c.type == t ? 1 : 0;
    return n;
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
        ink.suggestAfterEdits = false;
    }
    PenEvent ev(PenAction a, Vec2 p) {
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
    void tap(Vec2 p) {
        ink.handle(ev(PenAction::Down, p));
        ink.handle(ev(PenAction::Up, p));
    }
    void drag(Vec2 from, Vec2 to) {
        ink.handle(ev(PenAction::Down, from));
        for (int i = 1; i <= 8; ++i) ink.handle(ev(PenAction::Move, lerp(from, to, i / 8.0)));
        ink.handle(ev(PenAction::Up, to));
    }
    // Constrain: select a, Constrain, tap b, choose the option with this label.
    InkController::DimensionResult constrain(Vec2 a, Vec2 b, const std::string& label) {
        tap(a);
        CHECK(ink.canStartConstrain());
        ink.startConstrain();
        CHECK(ink.pickingSecond());
        tap(b);
        auto r = ink.takeConstrainRequest();
        CHECK(r.has_value());
        if (!r) return InkController::DimensionResult::Invalid;
        for (std::size_t i = 0; i < r->choices.size(); ++i)
            if (r->choices[i].label == label) return ink.applyConstrain(*r, i);
        CHECK(false);  // the option wasn't offered
        return InkController::DimensionResult::Invalid;
    }
};

}  // namespace

TEST(Constrain, ChoicesFollowWhatWasPicked) {
    Rig r({line(1, {0, 0}, {40, 0}), line(2, {0, 20}, {40, 25}), circle(3, {80, 10}, 5), circle(4, {120, 10}, 8)});
    auto labels = [&](PrimitiveId a, PointRef ra, PrimitiveId b, PointRef rb) {
        std::string s;
        for (const auto& c : r.ink.constrainChoices(a, ra, b, rb)) s += c.label + ";";
        return s;
    };
    CHECK_EQ(labels(1, PointRef::Whole, 2, PointRef::Whole),
             std::string("Parallel;Perpendicular;Equal length;Symmetric about a line;"));
    CHECK_EQ(labels(1, PointRef::Whole, 3, PointRef::Whole), std::string("Tangent;"));
    CHECK_EQ(labels(3, PointRef::Whole, 4, PointRef::Whole),
             std::string("Tangent (outside);Tangent (inside);Concentric;Equal radius;Symmetric about a line;"));
    CHECK_EQ(labels(1, PointRef::End, 2, PointRef::Start), std::string("Coincident;Symmetric about a line;"));
    CHECK_EQ(labels(3, PointRef::Centre, 4, PointRef::Centre), std::string("Concentric;Symmetric about a line;"));
    CHECK_EQ(labels(1, PointRef::Whole, 1, PointRef::Whole), std::string("Horizontal;Vertical;"));
    CHECK(labels(1, PointRef::End, 3, PointRef::Whole).empty());  // a point and a piece: nothing yet
}

TEST(Constrain, ParallelPerpendicularEqualWithUndo) {
    Rig r({line(1, {0, 0}, {40, 0}), line(2, {0, 20}, {30, 28})}, {cons(ConstraintType::Horizontal, 1)});
    CHECK(r.constrain({20, 0.3}, {15, 24}, "Parallel") == InkController::DimensionResult::Ok);
    const Primitive* b = r.doc.findPrimitive(2);
    CHECK_NEAR(b->a.y, b->b.y, 1e-4);
    CHECK(find(r.doc, ConstraintType::Parallel));
    CHECK(r.ink.undo());
    CHECK(!find(r.doc, ConstraintType::Parallel));
    CHECK_NEAR(r.doc.findPrimitive(2)->b.y, 28.0, 1e-9);
    CHECK(r.constrain({20, 0.3}, {15, 24}, "Perpendicular") == InkController::DimensionResult::Ok);
    b = r.doc.findPrimitive(2);
    CHECK_NEAR(b->a.x, b->b.x, 1e-4);
    CHECK(r.ink.undo());
    CHECK(r.constrain({20, 0.3}, {15, 24}, "Equal length") == InkController::DimensionResult::Ok);
    CHECK_NEAR(length(*r.doc.findPrimitive(2)), length(*r.doc.findPrimitive(1)), 1e-4);
    // The same line twice: vertical. It's horizontal already: refused, nothing changes.
    const auto before = r.doc.geometry();
    CHECK(r.constrain({20, 0.3}, {25, 0.3}, "Vertical") == InkController::DimensionResult::Conflict);
    CHECK(r.doc.geometry() == before);
    CHECK(!find(r.doc, ConstraintType::Vertical));
}

TEST(Constrain, TangentLineAndCircleAndTwoCircles) {
    Rig r({line(1, {0, 0}, {60, 0}), circle(2, {30, 12}, 8), circle(3, {60, 30}, 5)},
          {cons(ConstraintType::Horizontal, 1)});
    CHECK(r.constrain({10, 0.3}, {30, 4.3}, "Tangent") == InkController::DimensionResult::Ok);
    const Primitive* c = r.doc.findPrimitive(2);
    CHECK_NEAR(pointLine(c->centre, *r.doc.findPrimitive(1)), c->radius, 1e-4);
    const Constraint* t = find(r.doc, ConstraintType::Tangent);
    CHECK(t && t->r1 == PointRef::Whole && t->r2 == PointRef::Centre);
    // Two circles touching outside, then inside.
    auto rim2 = [&] { return r.doc.findPrimitive(2)->centre + Vec2{0, r.doc.findPrimitive(2)->radius}; };
    CHECK(r.constrain(rim2(), {65, 30}, "Tangent (outside)") == InkController::DimensionResult::Ok);
    c = r.doc.findPrimitive(2);
    const Primitive* d = r.doc.findPrimitive(3);
    CHECK_NEAR(distance(c->centre, d->centre), c->radius + d->radius, 1e-4);
    CHECK(r.ink.undo());
    CHECK(r.constrain(rim2(), {65, 30}, "Tangent (inside)") == InkController::DimensionResult::Ok);
    c = r.doc.findPrimitive(2);
    d = r.doc.findPrimitive(3);
    CHECK_NEAR(distance(c->centre, d->centre), std::fabs(c->radius - d->radius), 1e-4);
    // Saved and loaded, inside flag and all.
    const Document back = loadFromString(saveToString(r.doc));
    int inside = 0;
    for (const auto& k : back.constraints()) inside += k.type == ConstraintType::Tangent && k.axis == 1 ? 1 : 0;
    CHECK_EQ(inside, 1);
}

TEST(Constrain, SymmetricPointsAndPiecesAboutAConstructionLine) {
    Primitive axis = line(9, {50, -20}, {50, 60});
    axis.construction = true;
    Rig r({line(1, {10, 0}, {30, 10}), line(2, {72, 1}, {88, -2}), circle(3, {20, 40}, 6), circle(4, {83, 38}, 4), axis});
    // Two lines: end to end, whichever way the mirror lies.
    CHECK(r.constrain({20, 5}, {80, -0.5}, "Symmetric about a line") == InkController::DimensionResult::Ok);
    CHECK(r.ink.pickingSecond());
    CHECK(r.ink.pickingFor() == InkController::PickFor::Axis);
    r.tap({50, 30});  // the mirror line
    CHECK(!r.ink.pickingSecond());
    auto res = r.ink.takeSymmetricResult();
    CHECK(res && *res == InkController::DimensionResult::Ok);
    CHECK_EQ(count(r.doc, ConstraintType::Symmetric), 2);
    const Primitive* a = r.doc.findPrimitive(1);
    const Primitive* b = r.doc.findPrimitive(2);
    auto mirrored = [](Vec2 p) { return Vec2{100 - p.x, p.y}; };
    CHECK(distance(mirrored(a->a), b->b) < 1e-3);  // start of one on the end of the other (the nearer way)
    CHECK(distance(mirrored(a->b), b->a) < 1e-3);
    // Two circles: centres mirrored and the same radius.
    CHECK(r.constrain({26, 40}, {87, 38}, "Symmetric about a line") == InkController::DimensionResult::Ok);
    r.tap({50, 50});
    res = r.ink.takeSymmetricResult();
    CHECK(res && *res == InkController::DimensionResult::Ok);
    const Primitive* c = r.doc.findPrimitive(3);
    const Primitive* d = r.doc.findPrimitive(4);
    CHECK(distance(mirrored(c->centre), d->centre) < 1e-3);
    CHECK_NEAR(c->radius, d->radius, 1e-4);
    // One undo step each.
    CHECK(r.ink.undo());
    CHECK_EQ(count(r.doc, ConstraintType::Symmetric), 2);
    // Saved with the mirror line.
    const Document back = loadFromString(saveToString(r.doc));
    int withAxis = 0;
    for (const auto& k : back.constraints()) withAxis += k.type == ConstraintType::Symmetric && k.p3 == 9 ? 1 : 0;
    CHECK_EQ(withAxis, 2);
    CHECK(back.findPrimitive(9)->construction);
    // Mirroring about something that isn't a line: refused.
    r.ink.undo();
    CHECK(r.constrain({26, 40}, {87, 38}, "Symmetric about a line") == InkController::DimensionResult::Ok);
    r.tap({20 + 6, 40});  // a circle
    res = r.ink.takeSymmetricResult();
    CHECK(res && *res == InkController::DimensionResult::Invalid);
}

TEST(Constrain, SymmetricPointsSolveAndDeleteTheLineDropsIt) {
    Primitive axis = line(9, {0, 0}, {0, 50});
    axis.construction = true;
    std::vector<Primitive> g{line(1, {-20, 10}, {-5, 30}), line(2, {7, 12}, {25, 30}), axis};
    Rig r(g);
    Constraint s;
    s.type = ConstraintType::Symmetric;
    s.p1 = 1;
    s.r1 = PointRef::Start;
    s.p2 = 2;
    s.r2 = PointRef::End;
    s.p3 = 9;
    CHECK(r.ink.applyConstraints({s}, "Symmetric") == InkController::DimensionResult::Ok);
    const Vec2 pa = r.doc.findPrimitive(1)->a, pb = r.doc.findPrimitive(2)->b;
    CHECK_NEAR(pa.x, -pb.x, 1e-4);
    CHECK_NEAR(pa.y, pb.y, 1e-4);
    // Deleting the mirror line takes the constraint with it.
    std::vector<Primitive> gg = r.doc.geometry();
    std::vector<Constraint> cc = r.doc.constraints();
    CHECK(removePrimitive(gg, cc, 9));
    CHECK(cc.empty());
}

TEST(Constrain, ConstructionFlagToggleDrawAndSave) {
    Rig r({line(1, {0, 0}, {40, 0})});
    r.tap({20, 0.3});
    CHECK(!r.ink.selectedIsConstruction());
    CHECK(r.ink.toggleConstructionSelected());
    CHECK(r.doc.findPrimitive(1)->construction);
    CHECK(r.ink.selectedIsConstruction());
    CHECK(r.ink.undo());
    CHECK(!r.doc.findPrimitive(1)->construction);
    // Construction mode: new strokes and their geometry are construction.
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    ink.constructionMode = true;
    ink.autoJoin = false;
    PenEvent e;
    e.kind = PointerKind::Pen;
    e.pointerId = 1;
    e.hasPressure = true;
    e.pressure = 0.6;
    double t = 0;
    for (int i = 0; i <= 20; ++i) {
        e.action = i == 0 ? PenAction::Down : PenAction::Move;
        e.pos = {i * 2.0, 0};
        e.timeMs = (t += 8);
        ink.handle(e);
    }
    e.action = PenAction::Up;
    ink.handle(e);
    CHECK_EQ(doc.strokes().size(), std::size_t(1));
    CHECK(doc.strokes()[0].construction);
    CHECK(ink.cleanUp() >= 1);
    CHECK(!doc.geometry().empty() && doc.geometry()[0].construction);
    const Document back = loadFromString(saveToString(doc));
    CHECK(back.strokes()[0].construction && back.geometry()[0].construction);
    // Still a line to snap to.
    const auto s = findSnap(back.geometry(), back.geometry()[0].b + Vec2{0.5, 0.5}, 3.0, {});
    CHECK(s && s->kind == SnapKind::End);
}

TEST(Constrain, DragALineEndParallelOrSquareToAnother) {
    const std::vector<Primitive> g{line(1, {0, 0}, {40, 10}), line(2, {0, 30}, {30, 37})};
    DragSession d(g, {}, Handle{2, HandleKind::End, {30, 37}}, {30, 37});
    d.setSnap(3.0, true);
    d.moveTo({60, 44.5});  // nearly parallel to line 1 (slope 1/4) from (0, 30)
    CHECK(d.snap() && d.snap()->kind == SnapKind::Parallel && d.snap()->id == 1);
    CHECK(!d.snap()->guides.empty());
    const Primitive& l2 = d.geometry()[1];
    CHECK_NEAR(cross(normalized(l2.b - l2.a), normalized(g[0].b - g[0].a)), 0.0, 1e-9);
    auto k = d.snapConstraints();
    CHECK(k.size() == 1 && k[0].type == ConstraintType::Parallel && k[0].p1 == 2 && k[0].p2 == 1);
    d.moveTo({-7.5, 58});  // nearly square to line 1
    CHECK(d.snap() && d.snap()->kind == SnapKind::Perpendicular);
    // Level: horizontal.
    d.moveTo({25, 31});
    CHECK(d.snap() && d.snap()->kind == SnapKind::Horizontal);
    k = d.snapConstraints();
    CHECK(k.size() == 1 && k[0].type == ConstraintType::Horizontal);
}

TEST(Constrain, DragALineEndToTouchACircle) {
    // From (0, 0) towards a circle at (40, 10) r 10: the tangent point.
    Rig r({line(1, {0, 0}, {30, -5}), circle(2, {40, 10}, 10)});
    r.tap({15, -2.5});
    CHECK_EQ(r.ink.selectedPrimitive(), PrimitiveId(1));
    // The tangent point from the origin (upper side).
    const double dc = std::sqrt(40.0 * 40 + 10 * 10);
    const double a = std::acos(10.0 / dc);
    const Vec2 w = normalized(Vec2{-40, -10});
    const Vec2 tp = Vec2{40, 10} + Vec2{w.x * std::cos(-a) - w.y * std::sin(-a), w.x * std::sin(-a) + w.y * std::cos(-a)} * 10.0;
    r.drag({30, -5}, tp + Vec2{0.8, 0.6});
    const Primitive* l = r.doc.findPrimitive(1);
    const Primitive* c = r.doc.findPrimitive(2);
    CHECK_NEAR(pointLine(c->centre, *l), c->radius, 1e-3);
    const Constraint* t = find(r.doc, ConstraintType::Tangent);
    CHECK(t && t->p1 == 1 && t->p2 == 2);
    CHECK(r.ink.undo());
    CHECK(!find(r.doc, ConstraintType::Tangent));
}

TEST(Constrain, DragACircleToTouchALineOrCircle) {
    // By its centre: rim onto the line.
    Rig r({line(1, {0, 0}, {60, 0}), circle(2, {30, 12}, 10), circle(3, {80, 40}, 5)}, {cons(ConstraintType::Horizontal, 1)});
    r.tap({40, 12});  // the circle's rim: select it
    CHECK_EQ(r.ink.selectedPrimitive(), PrimitiveId(2));
    r.drag({30, 12}, {31, 10.8});
    const Primitive* c = r.doc.findPrimitive(2);
    CHECK_NEAR(c->centre.y, 10.0, 1e-3);  // touching the line from above (y down: the line is at 0)
    CHECK(find(r.doc, ConstraintType::Tangent));
    CHECK(r.ink.undo());
    // By its rim: the radius grows to touch the other circle.
    DragSession d(r.doc.geometry(), r.doc.constraints(), Handle{2, HandleKind::Rim, {40, 12}}, {40, 12});
    d.setSnap(3.0, true);
    const double dc = distance(Vec2{30, 12}, Vec2{80, 40});
    const Vec2 w = normalized(Vec2{80, 40} - Vec2{30, 12});
    d.moveTo(Vec2{30, 12} + w * (dc - 5 - 0.7));
    CHECK(d.snap() && d.snap()->kind == SnapKind::Tangent && d.snap()->id == 3);
    CHECK_NEAR(d.geometry()[1].radius, dc - 5, 1e-6);
    auto k = d.snapConstraints();
    CHECK(k.size() == 1 && k[0].type == ConstraintType::Tangent && k[0].r1 == PointRef::Centre && k[0].axis == 0);
}

TEST(Constrain, EqualLengthAndRadiusSnaps) {
    const std::vector<Primitive> g{line(1, {0, 0}, {40, 0}), line(2, {0, 30}, {20, 45}), circle(3, {100, 0}, 7),
                                   circle(4, {140, 0}, 4)};
    // A line end dragged out to (nearly) the other line's length, off any direction.
    DragSession d(g, {}, Handle{2, HandleKind::End, {20, 45}}, {20, 45});
    d.setSnap(3.0, true);
    const Vec2 dir = normalized(Vec2{25, 31});
    d.moveTo(Vec2{0, 30} + dir * 41.0);
    CHECK(d.snap() && d.snap()->kind == SnapKind::EqualLength && d.snap()->id == 1);
    CHECK_NEAR(length(d.geometry()[1]), 40.0, 1e-6);
    auto k = d.snapConstraints();
    CHECK(k.size() == 1 && k[0].type == ConstraintType::EqualLength);
    // A circle's rim dragged to (nearly) the other's radius.
    DragSession e(g, {}, Handle{4, HandleKind::Rim, {144, 0}}, {144, 0});
    e.setSnap(3.0, true);
    e.moveTo({146.6, 0});
    CHECK(e.snap() && e.snap()->kind == SnapKind::EqualRadius && e.snap()->id == 3);
    CHECK_NEAR(e.geometry()[3].radius, 7.0, 1e-6);
    // Snap off: nothing.
    DragSession f(g, {}, Handle{4, HandleKind::Rim, {144, 0}}, {144, 0});
    f.setSnap(3.0, false);
    f.moveTo({146.6, 0});
    CHECK(!f.snap().has_value());
}

TEST(Constrain, SuggestForWhatChanged) {
    Primitive axis = line(9, {50, -20}, {50, 60});
    axis.construction = true;
    // A line nearly touching a circle, and two points nearly mirrored.
    Rig r({line(1, {0, 0}, {40, 0}), circle(2, {20, 7.7}, 8), line(3, {30, 30}, {40, 40}), line(4, {60.3, 40.2}, {70.2, 29.8}),
           axis});
    r.tap({20, 0.3});
    CHECK(r.ink.suggestNow() > 0);
    bool tangent = false;
    for (const auto& s : r.ink.suggestions())
        tangent = tangent || (s.constraint.type == ConstraintType::Tangent && s.constraint.involves(1) &&
                              s.constraint.involves(2));
    CHECK(tangent);
    r.ink.dismissSuggestions();
    r.tap({35, 35});  // line 3
    r.ink.suggestNow();
    bool sym = false;
    for (const auto& s : r.ink.suggestions())
        sym = sym || (s.constraint.type == ConstraintType::Symmetric && s.constraint.p3 == 9);
    CHECK(sym);
    CHECK(r.ink.acceptSuggestions() > 0);
    const Primitive* l3 = r.doc.findPrimitive(3);
    const Primitive* l4 = r.doc.findPrimitive(4);
    CHECK_NEAR(100 - l3->b.x, l4->a.x, 1e-3);  // (40, 40) mirrors (60, 40)
    CHECK_NEAR(l3->b.y, l4->a.y, 1e-3);
    // After a drag (auto suggest on): suggestions for what moved.
    r.ink.suggestAfterEdits = true;
    r.ink.snapDrag = false;  // a snap would make it tangent itself
    r.tap({200, 200});  // clear the selection
    r.tap({20, 15.7});  // the circle
    CHECK_EQ(r.ink.selectedPrimitive(), PrimitiveId(2));
    r.drag({20, 7.7}, {21, 7.6});
    CHECK(!r.ink.suggestions().empty());
}
