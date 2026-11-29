#include "pensketch/ink_controller.h"
#include "testing.h"

using namespace pensketch;

namespace {

struct Rig {
    Document doc;
    UndoStack undo;
    InkController ink{doc, undo};
    double t = 0;

    Rig() { ink.curve = PressureCurve{1.0, 1.0}; }

    PenEvent ev(PenAction a, Vec2 p, PointerKind k = PointerKind::Pen, std::uint32_t id = 1) {
        PenEvent e;
        e.action = a;
        e.kind = k;
        e.pointerId = id;
        e.pos = p;
        e.timeMs = (t += 5);
        e.pressure = 0.8;
        e.hasPressure = k == PointerKind::Pen;
        return e;
    }
    void stroke(std::initializer_list<Vec2> path, PointerKind k = PointerKind::Pen,
                bool eraser = false) {
        auto it = path.begin();
        PenEvent d = ev(PenAction::Down, *it, k);
        d.eraser = eraser;
        ink.handle(d);
        for (++it; it != path.end(); ++it) {
            PenEvent m = ev(PenAction::Move, *it, k);
            m.eraser = eraser;
            ink.handle(m);
        }
        PenEvent u = ev(PenAction::Up, *(path.end() - 1), k);
        u.eraser = eraser;
        ink.handle(u);
    }
};

}  // namespace

TEST(InkController, DrawsAStroke) {
    Rig r;
    r.ink.handle(r.ev(PenAction::HoverEnter, {0, 0}));
    r.ink.handle(r.ev(PenAction::Down, {0, 0}));
    CHECK(r.ink.activeStroke() != nullptr);
    CHECK(r.doc.empty());  // not committed until the pen lifts
    r.ink.handle(r.ev(PenAction::Move, {1, 0}));
    r.ink.handle(r.ev(PenAction::Move, {2, 0}));
    CHECK_EQ(r.ink.activeStroke()->points.size(), std::size_t(3));
    r.ink.handle(r.ev(PenAction::Up, {2, 0}));
    CHECK(r.ink.activeStroke() == nullptr);
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK_EQ(r.doc.strokes()[0].points.size(), std::size_t(3));
    CHECK(r.undo.canUndo());
}

TEST(InkController, StrokeTimesStartAtZeroAndPressureKept) {
    Rig r;
    r.stroke({{0, 0}, {1, 0}, {2, 0}});
    const auto& p = r.doc.strokes()[0].points;
    CHECK_NEAR(p[0].timeMs, 0, 0);
    CHECK_NEAR(p[1].timeMs, 5, 1e-9);
    CHECK_NEAR(p[0].pressure, 0.8, 1e-12);
}

TEST(InkController, UsesCurrentStyle) {
    Rig r;
    r.ink.style.widthMm = 1.7;
    r.stroke({{0, 0}, {1, 0}});
    CHECK_NEAR(r.doc.strokes()[0].style.widthMm, 1.7, 0);
}

TEST(InkController, DuplicatePositionsCollapse) {
    Rig r;
    r.ink.handle(r.ev(PenAction::Down, {0, 0}));
    PenEvent m = r.ev(PenAction::Move, {0, 0});
    m.pressure = 1.0;
    r.ink.handle(m);
    CHECK_EQ(r.ink.activeStroke()->points.size(), std::size_t(1));
    CHECK_NEAR(r.ink.activeStroke()->points[0].pressure, 1.0, 0);  // firmer pressure kept
}

TEST(InkController, TapMakesADot) {
    Rig r;
    r.stroke({{3, 3}});
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK_EQ(r.doc.strokes()[0].points.size(), std::size_t(1));
}

TEST(InkController, MouseWithoutPressureUsesHalf) {
    Rig r;
    r.stroke({{0, 0}, {5, 0}}, PointerKind::Mouse);
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK_NEAR(r.doc.strokes()[0].points[0].pressure, 0.5, 0);
}

TEST(InkController, TouchIgnoredByDefault) {
    Rig r;
    r.stroke({{0, 0}, {5, 0}}, PointerKind::Touch);
    CHECK(r.doc.empty());
}

TEST(InkController, TouchDrawsWhenEnabledAndPenAway) {
    Rig r;
    r.ink.touchDraws = true;
    r.stroke({{0, 0}, {5, 0}}, PointerKind::Touch);
    CHECK_EQ(r.doc.size(), std::size_t(1));
}

TEST(InkController, PalmRejectedWhilePenInRange) {
    Rig r;
    r.ink.touchDraws = true;
    r.ink.handle(r.ev(PenAction::HoverEnter, {0, 0}));
    CHECK(r.ink.penInRange());
    r.stroke({{0, 0}, {5, 0}}, PointerKind::Touch);
    CHECK(r.doc.empty());
    r.ink.handle(r.ev(PenAction::HoverLeave, {0, 0}));
    CHECK(!r.ink.penInRange());
    r.stroke({{0, 0}, {5, 0}}, PointerKind::Touch);
    CHECK_EQ(r.doc.size(), std::size_t(1));
}

TEST(InkController, PalmDuringPenStrokeDoesNotInterrupt) {
    Rig r;
    r.ink.touchDraws = true;
    r.ink.handle(r.ev(PenAction::Down, {0, 0}));
    r.ink.handle(r.ev(PenAction::Down, {50, 50}, PointerKind::Touch, 7));
    r.ink.handle(r.ev(PenAction::Move, {1, 0}));
    r.ink.handle(r.ev(PenAction::Up, {50, 50}, PointerKind::Touch, 7));
    r.ink.handle(r.ev(PenAction::Up, {2, 0}));
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK_EQ(r.doc.strokes()[0].points.size(), std::size_t(3));
}

TEST(InkController, PenArrivingCancelsFingerStroke) {
    Rig r;
    r.ink.touchDraws = true;
    r.ink.handle(r.ev(PenAction::Down, {0, 0}, PointerKind::Touch, 7));
    r.ink.handle(r.ev(PenAction::Move, {3, 0}, PointerKind::Touch, 7));
    r.ink.handle(r.ev(PenAction::HoverEnter, {10, 10}));
    CHECK(r.ink.activeStroke() == nullptr);
    r.stroke({{10, 10}, {12, 10}});
    CHECK_EQ(r.doc.size(), std::size_t(1));
}

TEST(InkController, CancelDiscardsStroke) {
    Rig r;
    r.ink.handle(r.ev(PenAction::Down, {0, 0}));
    r.ink.handle(r.ev(PenAction::Move, {1, 0}));
    r.ink.handle(r.ev(PenAction::Cancel, {1, 0}));
    CHECK(r.ink.activeStroke() == nullptr);
    CHECK(r.doc.empty());
    CHECK(!r.undo.canUndo());
}

TEST(InkController, HoverLeaveClosesAStrokeWithMissedUp) {
    Rig r;
    r.ink.handle(r.ev(PenAction::Down, {0, 0}));
    r.ink.handle(r.ev(PenAction::Move, {1, 0}));
    r.ink.handle(r.ev(PenAction::HoverLeave, {1, 0}));
    CHECK_EQ(r.doc.size(), std::size_t(1));
}

TEST(InkController, EraserRemovesStrokesAsOneUndoStep) {
    Rig r;
    r.stroke({{0, 0}, {10, 0}});
    r.stroke({{0, 5}, {10, 5}});
    r.stroke({{0, 50}, {10, 50}});
    CHECK_EQ(r.doc.size(), std::size_t(3));
    r.ink.eraserRadiusMm = 1.0;
    r.stroke({{5, -3}, {5, 2}, {5, 8}}, PointerKind::Pen, /*eraser=*/true);
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK_NEAR(r.doc.strokes()[0].points[0].pos.y, 50, 0);
    CHECK_EQ(r.undo.undoName(), std::string("Erase"));
    CHECK(r.ink.undo());
    CHECK_EQ(r.doc.size(), std::size_t(3));
    CHECK_NEAR(r.doc.strokes()[0].points[0].pos.y, 0, 0);  // original order back
    CHECK_NEAR(r.doc.strokes()[1].points[0].pos.y, 5, 0);
}

TEST(InkController, EraserMissingEverythingAddsNoUndoStep) {
    Rig r;
    r.stroke({{0, 0}, {10, 0}});
    const auto before = r.undo.undoCount();
    r.stroke({{50, 50}, {60, 60}}, PointerKind::Pen, true);
    CHECK_EQ(r.undo.undoCount(), before);
    CHECK_EQ(r.doc.size(), std::size_t(1));
}

TEST(InkController, CancelledEraseRestoresStrokes) {
    Rig r;
    r.stroke({{0, 0}, {10, 0}});
    PenEvent d = r.ev(PenAction::Down, {5, 0});
    d.eraser = true;
    r.ink.handle(d);
    CHECK(r.doc.empty());
    r.ink.handle(r.ev(PenAction::Cancel, {5, 0}));
    CHECK_EQ(r.doc.size(), std::size_t(1));
}

TEST(InkController, EraserCursorShownWhenHoveringWithEraserEnd) {
    Rig r;
    PenEvent h = r.ev(PenAction::HoverEnter, {4, 4});
    CHECK(!r.ink.eraserCursor().has_value());
    h.eraser = true;
    r.ink.handle(h);
    CHECK(r.ink.eraserCursor().has_value());
    CHECK(*r.ink.eraserCursor() == Vec2(4, 4));
    r.ink.handle(r.ev(PenAction::HoverLeave, {4, 4}));
    CHECK(!r.ink.eraserCursor().has_value());
}

TEST(InkController, UndoRedoClearThroughController) {
    Rig r;
    r.stroke({{0, 0}, {1, 0}});
    r.stroke({{0, 1}, {1, 1}});
    r.ink.clear();
    CHECK(r.doc.empty());
    CHECK(r.ink.undo());
    CHECK_EQ(r.doc.size(), std::size_t(2));
    CHECK(r.ink.undo());
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK(r.ink.redo());
    CHECK_EQ(r.doc.size(), std::size_t(2));
}

TEST(InkController, ClearOnEmptyDocumentAddsNoUndoStep) {
    Rig r;
    r.ink.clear();
    CHECK(!r.undo.canUndo());
}

TEST(InkController, UndoDuringStrokeAbandonsIt) {
    Rig r;
    r.stroke({{0, 0}, {1, 0}});
    r.ink.handle(r.ev(PenAction::Down, {5, 5}));
    r.ink.undo();
    CHECK(r.ink.activeStroke() == nullptr);
    CHECK(r.doc.empty());
}

TEST(InkController, ReportsChanges) {
    Rig r;
    r.ink.takeChanges();
    r.ink.handle(r.ev(PenAction::Hover, {1, 1}));
    unsigned c = r.ink.takeChanges();
    CHECK((c & kChangePenState) != 0);
    CHECK((c & kChangeDocument) == 0);
    r.ink.handle(r.ev(PenAction::Down, {1, 1}));
    c = r.ink.takeChanges();
    CHECK((c & kChangeActiveStroke) != 0);
    r.ink.handle(r.ev(PenAction::Up, {1, 1}));
    c = r.ink.takeChanges();
    CHECK((c & kChangeDocument) != 0);
    CHECK_EQ(r.ink.takeChanges(), unsigned(kChangeNone));
}

TEST(InkController, PenStateForReadout) {
    Rig r;
    PenEvent e = r.ev(PenAction::Down, {2, 3});
    e.tiltX = 30;
    e.hasTilt = true;
    e.buttons = kButtonBarrel;
    r.ink.handle(e);
    const PenState& s = r.ink.penState();
    CHECK(s.inRange);
    CHECK(s.inContact);
    CHECK_NEAR(s.pressure, 0.8, 1e-12);
    CHECK_NEAR(s.tiltX, 30, 0);
    CHECK_EQ(s.buttons, std::uint32_t(kButtonBarrel));
    r.ink.handle(r.ev(PenAction::Up, {2, 3}));
    CHECK(!r.ink.penState().inContact);
    CHECK_NEAR(r.ink.penState().pressure, 0, 0);
}

TEST(InkController, EraseToolErasesWithThePenTip) {
    // For a tablet with no keyboard and a pen without an eraser end.
    Rig r;
    r.stroke({{0, 0}, {10, 0}});
    r.stroke({{0, 20}, {10, 20}});
    r.ink.setTool(Tool::Erase);
    r.stroke({{5, -3}, {5, 3}});  // the pen tip, not the eraser end
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK(r.ink.eraserCursor() == std::nullopt || r.ink.tool() == Tool::Erase);
    r.ink.setTool(Tool::Draw);
    r.stroke({{0, 40}, {10, 40}});
    CHECK_EQ(r.doc.size(), std::size_t(2));
}

// ---- The pen's barrel button: a Select-tool stroke whatever the tool ----

namespace {

Primitive barrelLine(PrimitiveId id, Vec2 a, Vec2 b) {
    Primitive p = Primitive::line(a, b);
    p.id = id;
    return p;
}

void barrelStroke(Rig& r, std::initializer_list<Vec2> path, bool barrel = true) {
    auto it = path.begin();
    PenEvent d = r.ev(PenAction::Down, *it);
    if (barrel) d.buttons = kButtonBarrel;
    r.ink.handle(d);
    for (++it; it != path.end(); ++it) {
        PenEvent m = r.ev(PenAction::Move, *it);
        if (barrel) m.buttons = kButtonBarrel;
        r.ink.handle(m);
    }
    PenEvent u = r.ev(PenAction::Up, *(path.end() - 1));
    if (barrel) u.buttons = kButtonBarrel;
    r.ink.handle(u);
    r.ink.takeChanges();
}

}  // namespace

TEST(InkController, BarrelTapSelectsInsteadOfInking) {
    Rig r;
    r.ink.handleRadiusMm = 2.0;
    r.doc.setGeometry({barrelLine(1, {0, 0}, {40, 0})}, {});
    CHECK(r.ink.tool() == Tool::Draw);
    barrelStroke(r, {{20, 0.5}});
    CHECK(r.doc.strokes().empty());  // no ink
    CHECK_EQ(r.ink.selectedPrimitive(), PrimitiveId(1));
    CHECK(r.ink.tool() == Tool::Select);  // stays while something is selected (its bar works)
    CHECK(r.ink.barrelSelecting());
    // The plain tip on empty space: back to drawing, straight away.
    r.stroke({{10, 20}, {20, 25}, {30, 20}});
    CHECK(r.ink.tool() == Tool::Draw);
    CHECK(!r.ink.barrelSelecting());
    CHECK_EQ(r.ink.selectedPrimitive(), PrimitiveId(0));
    CHECK_EQ(r.doc.strokes().size(), std::size_t(1));
}

TEST(InkController, BarrelTapOnNothingGoesStraightBack) {
    Rig r;
    r.ink.setTool(Tool::Erase);
    barrelStroke(r, {{50, 50}});
    CHECK(r.ink.tool() == Tool::Erase);  // nothing selected: the tool as it was
    CHECK(r.doc.strokes().empty());
}

TEST(InkController, BarrelLassoSelectsStrokes) {
    Rig r;
    r.stroke({{10, 10}, {12, 11}, {14, 10}});
    CHECK_EQ(r.doc.strokes().size(), std::size_t(1));
    barrelStroke(r, {{0, 0}, {30, 0}, {30, 30}, {0, 30}, {0, 1}});
    CHECK_EQ(r.doc.strokes().size(), std::size_t(1));  // the lasso isn't ink
    CHECK_EQ(r.ink.selection().size(), std::size_t(1));
    CHECK(r.ink.tool() == Tool::Select);
}

TEST(InkController, BarrelDragsAHandleAndSnapsAsUsual) {
    Rig r;
    r.ink.handleRadiusMm = 2.0;
    r.ink.snapDrag = true;
    r.doc.setGeometry({barrelLine(1, {0, 0}, {40, 0}), barrelLine(2, {0, 30}, {30, 30})}, {});
    barrelStroke(r, {{15, 30.5}});  // select line 2
    CHECK_EQ(r.ink.selectedPrimitive(), PrimitiveId(2));
    barrelStroke(r, {{30, 30}, {35, 15}, {41, 1.5}});  // drag its end near line 1's end
    const Primitive* l2 = r.doc.findPrimitive(2);
    CHECK_NEAR(l2->b.x, 40.0, 1e-9);  // snapped (the barrel no longer turns snapping off)
    CHECK_NEAR(l2->b.y, 0.0, 1e-9);
    CHECK(r.doc.strokes().empty());
    // Choosing a tool on purpose ends it.
    r.ink.setTool(Tool::Select);
    CHECK(!r.ink.barrelSelecting());
    CHECK(r.ink.tool() == Tool::Select);
}

TEST(InkController, BarrelHoverShowsSelectAndTheEraserStillErases) {
    Rig r;
    PenEvent h = r.ev(PenAction::HoverEnter, {5, 5});
    h.buttons = kButtonBarrel;
    r.ink.handle(h);
    CHECK(r.ink.shownTool() == Tool::Select);
    CHECK(r.ink.tool() == Tool::Draw);
    PenEvent h2 = r.ev(PenAction::Hover, {6, 5});
    r.ink.handle(h2);
    CHECK(r.ink.shownTool() == Tool::Draw);
    // The eraser end (even with the barrel button reported) erases.
    r.stroke({{0, 0}, {10, 0}});
    CHECK_EQ(r.doc.strokes().size(), std::size_t(1));
    PenEvent d = r.ev(PenAction::Down, {5, 0});
    d.eraser = true;
    d.buttons = kButtonBarrel;
    r.ink.handle(d);
    PenEvent u = r.ev(PenAction::Up, {5, 0});
    u.eraser = true;
    r.ink.handle(u);
    CHECK(r.doc.strokes().empty());
    CHECK(r.ink.tool() == Tool::Draw);
}
