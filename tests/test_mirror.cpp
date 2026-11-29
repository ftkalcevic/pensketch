// Mirror: copies across a line, tied to the originals by symmetric
// constraints, so editing one side moves the other.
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

Constraint join(PrimitiveId p1, PointRef r1, PrimitiveId p2, PointRef r2) {
    static ConstraintId next = 9500;
    Constraint c;
    c.id = next++;
    c.type = ConstraintType::Coincident;
    c.p1 = p1;
    c.r1 = r1;
    c.p2 = p2;
    c.r2 = r2;
    return c;
}

Constraint single(ConstraintType t, PrimitiveId p) {
    static ConstraintId next = 9800;
    Constraint c;
    c.id = next++;
    c.type = t;
    c.p1 = p;
    return c;
}

Primitive axisLine() {
    Primitive a = line(9, {0, -50}, {0, 50});  // the y axis (x = 0)
    a.construction = true;
    return a;
}

Vec2 mx(Vec2 p) { return {-p.x, p.y}; }

int countType(const std::vector<Constraint>& cs, ConstraintType t) {
    int n = 0;
    for (const auto& c : cs) n += c.type == t ? 1 : 0;
    return n;
}

struct Ids {
    PrimitiveId next = 100;
    PrimitiveId operator()() { return next++; }
};

}  // namespace

TEST(Mirror, LineArcCircleSpline) {
    Primitive arc = Primitive::arcThrough({10, 0}, {20, -10}, {30, 0});
    arc.id = 2;
    Primitive circ = Primitive::circle({15, 30}, 4);
    circ.id = 3;
    Primitive sp = Primitive::spline({{10, 40}, {15, 45}, {20, 38}, {28, 44}});
    sp.id = 4;
    const std::vector<Primitive> g{line(1, {5, 5}, {25, 15}), arc, circ, sp, axisLine()};
    Ids ids;
    auto r = mirrorPieces(g, {}, {1, 2, 3, 4}, 9, std::ref(ids));
    CHECK(r.has_value());
    CHECK_EQ(r->copies.size(), std::size_t(4));
    auto copy = [&](PrimitiveId id) {
        for (const auto& p : r->geometry)
            if (p.id == r->copies.at(id)) return p;
        return Primitive{};
    };
    const Primitive l = copy(1);
    CHECK(distance(l.a, mx({5, 5})) < 1e-9 && distance(l.b, mx({25, 15})) < 1e-9);
    const Primitive a = copy(2);
    CHECK(a.kind == PrimitiveKind::Arc);
    CHECK(distance(a.a, mx(arc.a)) < 1e-9 && distance(a.b, mx(arc.b)) < 1e-9);
    CHECK(a.ccw != arc.ccw);  // runs the other way round
    CHECK_NEAR(sweep(a), -sweep(arc), 1e-9);
    CHECK(distance(pointAt(a, 0.5), mx(pointAt(arc, 0.5))) < 1e-6);  // the same bow, mirrored
    const Primitive c = copy(3);
    CHECK(distance(c.centre, mx({15, 30})) < 1e-9 && std::fabs(c.radius - 4) < 1e-12);
    const Primitive s = copy(4);
    CHECK(s.ctrl.size() == 4 && distance(s.ctrl[2], mx({20, 38})) < 1e-9);
    // Tied: line and spline ends, the arc's ends plus its radius, the circle's centre plus its radius.
    CHECK_EQ(countType(r->constraints, ConstraintType::Symmetric), 2 + 2 + 1 + 2);
    CHECK_EQ(countType(r->constraints, ConstraintType::EqualRadius), 2);
    for (const auto& k : r->constraints) CHECK(constraintError(r->geometry, k) < 1e-6);  // all hold already
    // The mirror line can't be a circle; nothing to copy is nothing.
    CHECK(!mirrorPieces(g, {}, {1}, 3, std::ref(ids)).has_value());
    CHECK(!mirrorPieces(g, {}, {9}, 9, std::ref(ids)).has_value());
}

TEST(Mirror, HalfProfileClosesOnTheLine) {
    // Half a profile against the line: the ends on the line are shared, not
    // copied apart, and the piece along the line isn't copied at all.
    std::vector<Primitive> g{line(1, {0, 0}, {20, 0}), line(2, {20, 0}, {20, 30}), line(3, {20, 30}, {0, 30}),
                             line(4, {0, 30}, {0, 0}), axisLine()};
    std::vector<Constraint> c{join(1, PointRef::End, 2, PointRef::Start), join(2, PointRef::End, 3, PointRef::Start),
                              join(3, PointRef::End, 4, PointRef::Start), join(4, PointRef::End, 1, PointRef::Start),
                              single(ConstraintType::Horizontal, 1), single(ConstraintType::Vertical, 2),
                              single(ConstraintType::Horizontal, 3)};
    Ids ids;
    auto r = mirrorPieces(g, c, {1, 2, 3, 4}, 9, std::ref(ids));
    CHECK(r.has_value());
    CHECK_EQ(r->copies.size(), std::size_t(3));  // line 4 lies on the mirror line
    CHECK(!r->copies.count(4));
    // Joins among the copies, and level / upright copied (the mirror line is upright).
    CHECK_EQ(countType(r->constraints, ConstraintType::Coincident) - 4, 2 + 2);  // 2 copied joins, 2 meetings on the line
    CHECK_EQ(countType(r->constraints, ConstraintType::Horizontal), 4);
    CHECK_EQ(countType(r->constraints, ConstraintType::Vertical), 2);
    // Each corner tied once: the two off the line symmetric, the two on it on the line.
    int sym = 0, onLine = 0;
    for (const auto& k : r->constraints)
        if (k.type == ConstraintType::Symmetric) (k.p1 == k.p2 ? onLine : sym)++;
    CHECK_EQ(sym, 2);
    CHECK_EQ(onLine, 2);
    for (const auto& k : r->constraints) CHECK(constraintError(r->geometry, k) < 1e-6);
    // A slanted mirror line: level and upright don't carry over.
    Primitive slant = line(9, {0, 0}, {30, 40});
    std::vector<Primitive> g2{line(1, {10, 0}, {30, 0}), slant};
    auto r2 = mirrorPieces(g2, {single(ConstraintType::Horizontal, 1)}, {1}, 9, std::ref(ids));
    CHECK(r2 && countType(r2->constraints, ConstraintType::Horizontal) == 1);
}

TEST(Mirror, InTheAppEditsFollowUndoAndSave) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    ink.handleRadiusMm = 2.0;
    ink.suggestAfterEdits = false;
    std::vector<Primitive> g{line(1, {5, 10}, {25, 10}), line(2, {25, 10}, {25, 30}), axisLine()};
    doc.setGeometry(g, {join(1, PointRef::End, 2, PointRef::Start)});
    ink.setTool(Tool::Select);
    // Select line 1, Mirror, tap the line.
    ink.selectPrimitive(1);
    CHECK(ink.canStartMirror());
    ink.startMirror();
    CHECK(ink.pickingSecond());
    CHECK(ink.pickingFor() == InkController::PickFor::Mirror);
    PenEvent e;
    e.kind = PointerKind::Pen;
    e.pointerId = 1;
    e.hasPressure = true;
    e.pressure = 0.6;
    e.action = PenAction::Down;
    e.pos = {0, 20};
    e.timeMs = 1;
    ink.handle(e);
    e.action = PenAction::Up;
    e.timeMs = 5;
    ink.handle(e);
    auto n = ink.takeMirrorResult();
    CHECK(n && *n == 1);
    CHECK_EQ(doc.geometry().size(), std::size_t(4));
    const PrimitiveId copy = ink.selectedPrimitive();  // the copy is selected
    CHECK(copy != 0 && copy != 1);
    const Primitive* q = doc.findPrimitive(copy);
    CHECK(q && distance(q->a, Vec2{-5, 10}) < 1e-6 && distance(q->b, Vec2{-25, 10}) < 1e-6);
    CHECK(q->source != 0);  // it has mirrored ink, so it can be erased
    // Editing the original moves the copy: drag line 1's start.
    std::vector<Primitive> gg = doc.geometry();
    DragSession d(gg, doc.constraints(), Handle{1, HandleKind::Start, {5, 10}}, {5, 10});
    d.moveTo({8, 4});
    d.finish();
    const Primitive* q2 = nullptr;
    for (const auto& p : d.geometry())
        if (p.id == copy) q2 = &p;
    CHECK(q2 && distance(q2->a, Vec2{-8, 4}) < 1e-3);
    // One undo step takes it all away (copy, its ink, its constraints).
    const std::size_t strokesWith = doc.strokes().size();
    CHECK(ink.undo());
    CHECK_EQ(doc.geometry().size(), std::size_t(3));
    CHECK_EQ(doc.strokes().size(), strokesWith - 1);
    CHECK_EQ(countType(doc.constraints(), ConstraintType::Symmetric), 0);
    CHECK(ink.redo());
    // Saved and loaded with its ties.
    const Document back = loadFromString(saveToString(doc));
    CHECK_EQ(countType(back.constraints(), ConstraintType::Symmetric), 2);
    CHECK_EQ(back.geometry().size(), std::size_t(4));
    // Mirroring across something that isn't a line does nothing.
    ink.selectPrimitive(2);
    ink.startMirror();
    e.action = PenAction::Down;
    e.pos = {25, 20.3};  // line 2 itself: a line, but it's what's mirrored
    ink.handle(e);
    e.action = PenAction::Up;
    ink.handle(e);
    n = ink.takeMirrorResult();
    CHECK(n && *n == 0);
}
