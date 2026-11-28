// Ink to geometry through the InkController: selection, clean up,
// suggestions, accepting, undo.
#include <cmath>

#include "pensketch/ink_controller.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;

namespace {

struct Rig {
    Document doc;
    UndoStack undo;
    InkController ink{doc, undo};
    double t = 0;

    PenEvent ev(PenAction a, Vec2 p, bool eraser = false) {
        PenEvent e;
        e.action = a;
        e.kind = PointerKind::Pen;
        e.pointerId = 1;
        e.pos = p;
        e.timeMs = (t += 5);
        e.pressure = 0.6;
        e.hasPressure = true;
        e.eraser = eraser;
        return e;
    }
    // Feeds a whole stroke through the controller.
    void draw(const Stroke& s, bool eraser = false) {
        const auto& pts = s.points;
        ink.handle(ev(PenAction::Down, pts.front().pos, eraser));
        for (std::size_t i = 1; i < pts.size(); ++i) ink.handle(ev(PenAction::Move, pts[i].pos, eraser));
        ink.handle(ev(PenAction::Up, pts.back().pos, eraser));
    }
    void tap(Vec2 p) {
        ink.handle(ev(PenAction::Down, p));
        ink.handle(ev(PenAction::Up, p));
    }
    int count(ConstraintType type) const {
        int n = 0;
        for (const auto& c : doc.constraints()) n += c.type == type;
        return n;
    }
};

Stroke rect(double x, double y, double w, double h, double wobble = 0.15) {
    return PathBuilder({x, y}, wobble).lineTo({x + w, y + 0.6}).lineTo({x + w - 0.5, y + h}).lineTo({x, y + h - 0.4}).lineTo({x, y + 0.3}).stroke();
}

}  // namespace

TEST(CleanUp, FitsAllUnfittedStrokes) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.draw(testhelp::circleStroke({80, 20}, 12, 0.15, 365));
    CHECK_EQ(r.ink.cleanUp(), 5);
    CHECK_EQ(r.doc.geometry().size(), std::size_t(5));
    CHECK(r.doc.isConverted(r.doc.strokes()[0].id));
    CHECK(r.doc.isConverted(r.doc.strokes()[1].id));
    // The rectangle's four joins are recorded straight away.
    CHECK_EQ(r.count(ConstraintType::Coincident), 4);
    // Nothing new to fit: a second clean up does nothing.
    CHECK_EQ(r.ink.cleanUp(), 0);
}

TEST(CleanUp, SuggestsAxisConstraintsForRoughRectangle) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    int h = 0, v = 0;
    for (const auto& s : r.ink.suggestions()) {
        h += s.constraint.type == ConstraintType::Horizontal;
        v += s.constraint.type == ConstraintType::Vertical;
        CHECK(s.accepted);  // all on by default
    }
    CHECK_EQ(h, 2);
    CHECK_EQ(v, 2);
}

TEST(CleanUp, AcceptMakesItSquare) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    const int n = static_cast<int>(r.ink.suggestions().size());
    CHECK_EQ(r.ink.acceptSuggestions(), n);
    CHECK(r.ink.suggestions().empty());
    CHECK(r.ink.lastSolve().converged);
    for (const auto& c : r.doc.constraints()) CHECK(constraintError(r.doc.geometry(), c) < 1e-3);
    // Undo the accept: constraints gone, rough geometry back.
    const std::size_t withAll = r.doc.constraints().size();
    CHECK(r.ink.undo());
    CHECK(r.doc.constraints().size() < withAll);
    CHECK_EQ(r.doc.geometry().size(), std::size_t(4));
    // Undo the clean up: no geometry, ink still there.
    CHECK(r.ink.undo());
    CHECK(r.doc.geometry().empty());
    CHECK_EQ(r.doc.size(), std::size_t(1));
}

TEST(CleanUp, TapLabelRejectsSuggestion) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    const auto labels = r.ink.suggestionLabels();
    CHECK(!labels.empty());
    const std::size_t strokesBefore = r.doc.size();
    r.tap(labels[0]);
    CHECK(!r.ink.suggestions()[0].accepted);
    CHECK_EQ(r.doc.size(), strokesBefore);  // the tap made no ink
    r.tap(labels[0]);
    CHECK(r.ink.suggestions()[0].accepted);
    // Reject one and accept: one fewer constraint than suggestions.
    r.tap(labels[0]);
    const int total = static_cast<int>(r.ink.suggestions().size());
    CHECK_EQ(r.ink.acceptSuggestions(), total - 1);
}

TEST(CleanUp, TapAwayFromLabelsStillDrawsADot) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    r.tap({200, 200});
    CHECK_EQ(r.doc.size(), std::size_t(2));
}

TEST(CleanUp, LabelsDoNotOverlap) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    const auto labels = r.ink.suggestionLabels();
    for (std::size_t i = 0; i < labels.size(); ++i)
        for (std::size_t j = i + 1; j < labels.size(); ++j)
            CHECK(distance(labels[i], labels[j]) >= r.ink.labelRadiusMm * 2.0);
}

TEST(CleanUp, DismissClearsSuggestions) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    r.ink.dismissSuggestions();
    CHECK(r.ink.suggestions().empty());
    CHECK_EQ(r.ink.acceptSuggestions(), 0);
}

TEST(CleanUp, LassoSelectsAndCleansOnlySelection) {
    Rig r;
    r.draw(PathBuilder({0, 0}).lineTo({20, 0}).stroke());
    r.draw(PathBuilder({0, 50}).lineTo({20, 50}).stroke());
    r.ink.setTool(Tool::Select);
    r.draw(PathBuilder({-5, -5}).lineTo({25, -5}).lineTo({25, 5}).lineTo({-5, 5}).lineTo({-5, -4}).stroke());
    CHECK_EQ(r.ink.selection().size(), std::size_t(1));
    CHECK_EQ(r.ink.selection()[0], r.doc.strokes()[0].id);
    CHECK_EQ(r.doc.size(), std::size_t(2));  // the lasso made no ink
    CHECK(r.ink.lasso().empty());
    CHECK_EQ(r.ink.cleanUp(), 1);
    CHECK(r.doc.isConverted(r.doc.strokes()[0].id));
    CHECK(!r.doc.isConverted(r.doc.strokes()[1].id));
    CHECK(r.ink.selection().empty());
}

TEST(CleanUp, TapSelectsAStroke) {
    Rig r;
    r.draw(PathBuilder({0, 0}).lineTo({20, 0}).stroke());
    r.ink.setTool(Tool::Select);
    r.tap({10, 0.3});
    CHECK_EQ(r.ink.selection().size(), std::size_t(1));
    r.tap({10, 0.3});
    CHECK(r.ink.selection().empty());
}

TEST(CleanUp, RefitReplacesOldGeometry) {
    Rig r;
    r.draw(PathBuilder({0, 0}).lineTo({20, 0}).stroke());
    r.ink.cleanUp();
    const PrimitiveId oldId = r.doc.geometry()[0].id;
    r.ink.selectAll();
    CHECK_EQ(r.ink.cleanUp(), 1);
    CHECK_EQ(r.doc.geometry().size(), std::size_t(1));
    CHECK(r.doc.geometry()[0].id != oldId);
}

TEST(CleanUp, ErasingGeometryRemovesItsStroke) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.draw(PathBuilder({0, 60}).lineTo({20, 60}).stroke());
    r.ink.cleanUp();
    r.ink.acceptSuggestions();
    // Erase across the rectangle's left side.
    r.draw(PathBuilder({-3, 12}).lineTo({3, 12}).stroke(), /*eraser=*/true);
    CHECK_EQ(r.doc.size(), std::size_t(1));
    CHECK_EQ(r.doc.geometry().size(), std::size_t(1));
    for (const auto& c : r.doc.constraints()) {
        CHECK(r.doc.findPrimitive(c.p1) != nullptr);
        if (c.p2) CHECK(r.doc.findPrimitive(c.p2) != nullptr);
    }
    // Undo brings the rectangle, its geometry and constraints back.
    r.ink.undo();
    CHECK_EQ(r.doc.size(), std::size_t(2));
    CHECK_EQ(r.doc.geometry().size(), std::size_t(5));
}

TEST(CleanUp, UndoDropsStaleSuggestions) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    CHECK(!r.ink.suggestions().empty());
    r.ink.undo();
    CHECK(r.ink.suggestions().empty());
}

TEST(CleanUp, ReportsChanges) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.takeChanges();
    r.ink.cleanUp();
    const unsigned c = r.ink.takeChanges();
    CHECK((c & kChangeDocument) != 0);
    CHECK((c & kChangeSuggestions) != 0);
}

// ---- The preview: what Enter would give, shown before accepting ----

namespace {
bool samePrimitive(const Primitive& a, const Primitive& b) {
    return a.id == b.id && a.kind == b.kind && distance(a.a, b.a) < 1e-9 && distance(a.b, b.b) < 1e-9 &&
           distance(a.centre, b.centre) < 1e-9 && std::fabs(a.radius - b.radius) < 1e-9;
}
}  // namespace

TEST(CleanUp, PreviewShowsWhatAcceptWillGive) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    CHECK(!r.ink.suggestions().empty());
    const std::vector<Primitive> before = r.doc.geometry();
    const std::uint64_t revision = r.doc.revision();
    const auto preview = r.ink.preview();  // a copy: accepting below clears the original
    CHECK(preview.solve.converged);
    CHECK_EQ(preview.geometry.size(), std::size_t(4));  // the four sides
    // Previewing changes nothing in the document and adds no undo step.
    CHECK_EQ(r.doc.revision(), revision);
    CHECK_EQ(r.doc.geometry().size(), before.size());
    for (std::size_t i = 0; i < before.size(); ++i) CHECK(samePrimitive(r.doc.geometry()[i], before[i]));
    // The preview is tidied: some sides moved from where they were drawn.
    int moved = 0;
    for (const auto& p : preview.geometry)
        if (!samePrimitive(p, *r.doc.findPrimitive(p.id))) ++moved;
    CHECK(moved > 0);

    // Accepting gives exactly the preview.
    r.ink.acceptSuggestions();
    for (const auto& p : preview.geometry) {
        const Primitive* q = r.doc.findPrimitive(p.id);
        CHECK(q != nullptr);
        if (q) CHECK(samePrimitive(*q, p));
    }
    CHECK(r.ink.preview().geometry.empty());
}

TEST(CleanUp, PreviewFollowsLabelsSwitchedOnAndOff) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    const std::size_t all = r.ink.preview().geometry.size();
    CHECK(all > 0);
    r.ink.setAllSuggestions(false);
    CHECK(r.ink.preview().geometry.empty());
    r.ink.setAllSuggestions(true);
    CHECK_EQ(r.ink.preview().geometry.size(), all);
    // Switch off one horizontal: that side stays as drawn in the preview.
    const auto labels = r.ink.suggestionLabels();
    std::size_t h = 0;
    while (h < r.ink.suggestions().size() && r.ink.suggestions()[h].constraint.type != ConstraintType::Horizontal) ++h;
    CHECK(h < r.ink.suggestions().size());
    if (h >= r.ink.suggestions().size()) return;
    const PrimitiveId side = r.ink.suggestions()[h].constraint.p1;
    const Vec2 roughA = r.doc.findPrimitive(side)->a, roughB = r.doc.findPrimitive(side)->b;
    CHECK(std::fabs(roughB.y - roughA.y) > 0.1);
    CHECK(r.ink.toggleSuggestionAt(labels[h]));
    bool stillSquare = true;
    for (const auto& p : r.ink.preview().geometry)
        if (p.id == side) stillSquare = std::fabs(p.b.y - p.a.y) < 1e-6;
    CHECK(!stillSquare);
}

TEST(CleanUp, PreviewGoesWithRejectAndUndo) {
    Rig r;
    r.draw(rect(0, 0, 40, 25));
    r.ink.cleanUp();
    CHECK(!r.ink.preview().geometry.empty());
    r.ink.dismissSuggestions();
    CHECK(r.ink.preview().geometry.empty());

    r.ink.undo();  // undo the clean up
    r.ink.cleanUp();
    CHECK(!r.ink.preview().geometry.empty());
    r.ink.undo();
    CHECK(r.ink.preview().geometry.empty());
}
