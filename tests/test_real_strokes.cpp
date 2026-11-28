// Clean up on sketches drawn with a real pen (saved from the app into
// tests/data). These catch what synthetic strokes miss: wobble that is
// smooth rather than random, bowed sides, hooks, open corners, overlaps.
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>

#include "pensketch/fitting.h"
#include "pensketch/ink_controller.h"
#include "pensketch/sketch_io.h"
#include "testing.h"

using namespace pensketch;

namespace {

Document loadData(const char* name) {
    Document doc = loadFromFile(std::filesystem::path(PENSKETCH_TEST_DATA) / name);
    doc.setGeometry({}, {});  // start from ink only
    return doc;
}

const Stroke& strokeById(const Document& doc, StrokeId id) {
    for (const auto& s : doc.strokes())
        if (s.id == id) return s;
    throw std::runtime_error("no such stroke");
}

std::string kinds(const StrokeFit& f) {
    std::string s;
    for (const auto& p : f.primitives)
        s += p.kind == PrimitiveKind::Line ? 'L' : p.kind == PrimitiveKind::Arc ? 'A' : 'C';
    return s;
}

// One shape after clean up: primitives linked by coincident constraints.
struct Shape {
    std::set<StrokeId> strokes;
    int lines = 0, arcs = 0, circles = 0;
    int looseEnds = 0;  // ends not joined to anything: 0 means closed
    std::vector<PrimitiveId> ids;
};

// Runs Clean up on every stroke and groups the result into shapes.
std::vector<Shape> cleanUpShapes(Document& doc, std::vector<Suggestion>* suggestions = nullptr) {
    UndoStack undo;
    InkController ink(doc, undo);
    ink.cleanUp();
    if (suggestions) *suggestions = ink.suggestions();
    std::map<PrimitiveId, PrimitiveId> parent;
    for (const auto& p : doc.geometry()) parent[p.id] = p.id;
    std::function<PrimitiveId(PrimitiveId)> root = [&](PrimitiveId id) {
        return parent[id] == id ? id : parent[id] = root(parent[id]);
    };
    std::set<std::pair<PrimitiveId, int>> held;
    for (const auto& c : doc.constraints()) {
        if (c.type != ConstraintType::Coincident) continue;
        parent[root(c.p1)] = root(c.p2);
        held.insert({c.p1, static_cast<int>(c.r1)});
        held.insert({c.p2, static_cast<int>(c.r2)});
    }
    std::map<PrimitiveId, Shape> byRoot;
    for (const auto& p : doc.geometry()) {
        Shape& s = byRoot[root(p.id)];
        s.strokes.insert(p.source);
        s.ids.push_back(p.id);
        if (p.kind == PrimitiveKind::Line) ++s.lines;
        else if (p.kind == PrimitiveKind::Arc) ++s.arcs;
        else ++s.circles;
        if (p.hasEnds())
            for (PointRef r : {PointRef::Start, PointRef::End})
                if (!held.count({p.id, static_cast<int>(r)})) ++s.looseEnds;
    }
    std::vector<Shape> out;
    for (auto& kv : byRoot) out.push_back(kv.second);
    return out;
}

const Shape* shapeWith(const std::vector<Shape>& shapes, StrokeId stroke) {
    for (const auto& s : shapes)
        if (s.strokes.count(stroke)) return &s;
    return nullptr;
}

bool suggested(const std::vector<Suggestion>& v, ConstraintType t, PrimitiveId id) {
    for (const auto& s : v)
        if (s.constraint.type == t && s.constraint.p1 == id && s.constraint.p2 == 0) return true;
    return false;
}

// Checks that the shape holding these strokes is exactly them, made of the
// given primitives, and closed.
void expectClosedShape(const std::vector<Shape>& shapes, const std::set<StrokeId>& strokes, int lines, int arcs,
                       const char* what) {
    const Shape* s = shapeWith(shapes, *strokes.begin());
    CHECK(s != nullptr);
    if (!s) return;
    if (s->strokes != strokes || s->lines != lines || s->arcs != arcs || s->looseEnds != 0)
        std::printf("    %s (stroke %d): %zu strokes, %d lines, %d arcs, %d loose ends\n", what,
                    static_cast<int>(*strokes.begin()), s->strokes.size(), s->lines, s->arcs, s->looseEnds);
    CHECK(s->strokes == strokes);
    CHECK_EQ(s->lines, lines);
    CHECK_EQ(s->arcs, arcs);
    CHECK_EQ(s->looseEnds, 0);
}

}  // namespace

// ---- frank_rectangle.json: the first pen test -----------------------------
// A rectangle drawn as two strokes. Stroke 9 is the top, right and bottom
// sides, with an overshoot hook at the top right corner and a bowed bottom;
// stroke 8 is the left side.

TEST(RealStrokes, FirstSketchSidesAreThreeLines) {
    const Document doc = loadData("frank_rectangle.json");
    for (double jitter : {0.2, 0.35, 0.6}) {  // tolerances follow the zoom
        FitOptions o;
        o.jitterMm = jitter;
        CHECK_EQ(kinds(fitStroke(strokeById(doc, 9), o)), std::string("LLL"));
    }
    CHECK_EQ(kinds(fitStroke(strokeById(doc, 6))), std::string("L"));
    CHECK_EQ(kinds(fitStroke(strokeById(doc, 7))), std::string("C"));
    CHECK_EQ(kinds(fitStroke(strokeById(doc, 8))), std::string("L"));
}

TEST(RealStrokes, FirstSketchRectangleCloses) {
    Document doc = loadData("frank_rectangle.json");
    const auto shapes = cleanUpShapes(doc);
    expectClosedShape(shapes, {8, 9}, 4, 0, "rectangle");
}

// ---- frank_sample2.json: rows of shapes ------------------------------------
// Row 1: rectangles (strokes 1+2, 3, 4, 5, 6, 7+8+9+10, 11, 12).
// Row 2: circles (13 to 21), lopsided, with lead-ins and overlaps.
// Row 3: rectangles with a slot cut in the top (22+23, 24+25, 26+27, 28),
//        and one with a round-bottomed slot (29).
// Row 4: rectangles with one chamfered corner (30+31, 32+33, and 34 with
//        the chamfer 35 drawn across the corner).
// Row 5: horizontal lines (36 to 38). Row 6: vertical lines (39 to 43).

TEST(RealStrokes, Sample2Rectangles) {
    Document doc = loadData("frank_sample2.json");
    const auto shapes = cleanUpShapes(doc);
    expectClosedShape(shapes, {1, 2}, 4, 0, "rectangle");
    for (StrokeId id : {3, 4, 5, 6, 11, 12}) expectClosedShape(shapes, {id}, 4, 0, "rectangle");
    expectClosedShape(shapes, {7, 8, 9, 10}, 4, 0, "four-stroke rectangle");
}

TEST(RealStrokes, Sample2Circles) {
    Document doc = loadData("frank_sample2.json");
    const auto shapes = cleanUpShapes(doc);
    for (StrokeId id = 13; id <= 21; ++id) {
        const Shape* s = shapeWith(shapes, id);
        CHECK(s != nullptr);
        if (!s) continue;
        if (s->circles != 1 || s->lines + s->arcs != 0)
            std::printf("    circle %d: %d lines %d arcs\n", static_cast<int>(id), s->lines, s->arcs);
        CHECK_EQ(s->circles, 1);
        CHECK_EQ(s->lines + s->arcs, 0);
    }
}

TEST(RealStrokes, Sample2SlottedRectangles) {
    Document doc = loadData("frank_sample2.json");
    const auto shapes = cleanUpShapes(doc);
    expectClosedShape(shapes, {22, 23}, 8, 0, "slotted rectangle");
    expectClosedShape(shapes, {24, 25}, 8, 0, "slotted rectangle");
    expectClosedShape(shapes, {26, 27}, 8, 0, "slotted rectangle");
    expectClosedShape(shapes, {28}, 8, 0, "slotted rectangle");
    expectClosedShape(shapes, {29}, 7, 1, "round-bottomed slot");
}

TEST(RealStrokes, Sample2ChamferedRectangles) {
    Document doc = loadData("frank_sample2.json");
    const auto shapes = cleanUpShapes(doc);
    expectClosedShape(shapes, {30, 31}, 5, 0, "chamfered rectangle");
    expectClosedShape(shapes, {32, 33}, 5, 0, "chamfered rectangle");
    expectClosedShape(shapes, {34, 35}, 5, 0, "chamfer drawn across the corner");
}

TEST(RealStrokes, Sample2HorizontalAndVerticalLines) {
    Document doc = loadData("frank_sample2.json");
    std::vector<Suggestion> sug;
    const auto shapes = cleanUpShapes(doc, &sug);
    for (StrokeId id = 36; id <= 43; ++id) {
        const Shape* s = shapeWith(shapes, id);
        CHECK(s != nullptr);
        if (!s) continue;
        CHECK(s->strokes == std::set<StrokeId>{id});
        CHECK_EQ(s->lines, 1);
        CHECK_EQ(s->arcs + s->circles, 0);
        CHECK(suggested(sug, id <= 38 ? ConstraintType::Horizontal : ConstraintType::Vertical, s->ids[0]));
    }
}

TEST(RealStrokes, Sample2AcceptingTidiesEverything) {
    Document doc = loadData("frank_sample2.json");
    UndoStack undo;
    InkController ink(doc, undo);
    ink.cleanUp();
    CHECK(ink.acceptSuggestions() > 0);
    CHECK(ink.lastSolve().converged);
    // Every rectangle side in row 1 ends up horizontal or vertical.
    for (const auto& p : doc.geometry()) {
        if (p.source > 12 || p.kind != PrimitiveKind::Line) continue;
        const Vec2 d = p.b - p.a;
        CHECK(std::fabs(d.x) < 1e-3 || std::fabs(d.y) < 1e-3);
    }
}
