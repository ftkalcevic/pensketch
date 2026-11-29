// Dimensions: lengths and radii that drive the geometry, driven (reference)
// ones, conflicts, the drawing, picking, dragging, the file format and undo.
#include <cmath>

#include "pensketch/dimension.h"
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

Constraint cons(ConstraintType t, PrimitiveId p1, PointRef r1 = PointRef::Start, PrimitiveId p2 = 0,
                PointRef r2 = PointRef::Start) {
    static ConstraintId next = 7000;
    Constraint c;
    c.id = next++;
    c.type = t;
    c.p1 = p1;
    c.r1 = r1;
    c.p2 = p2;
    c.r2 = r2;
    return c;
}

// A 40 x 20 constrained rectangle.
void rectangle(Document& doc) {
    std::vector<Primitive> g{line(1, {0, 0}, {40, 0}), line(2, {40, 0}, {40, 20}), line(3, {40, 20}, {0, 20}),
                             line(4, {0, 20}, {0, 0})};
    std::vector<Constraint> c;
    for (PrimitiveId i = 1; i <= 4; ++i)
        c.push_back(cons(ConstraintType::Coincident, i, PointRef::End, i % 4 + 1, PointRef::Start));
    c.push_back(cons(ConstraintType::Horizontal, 1));
    c.push_back(cons(ConstraintType::Horizontal, 3));
    c.push_back(cons(ConstraintType::Vertical, 2));
    c.push_back(cons(ConstraintType::Vertical, 4));
    doc.setGeometry(g, c);
}

const Constraint* dimOn(const Document& doc, PrimitiveId p) {
    for (const auto& c : doc.constraints())
        if (isDimension(c.type) && c.p1 == p) return &c;
    return nullptr;
}

}  // namespace

TEST(Dimension, TextAndParsing) {
    Constraint d;
    d.type = ConstraintType::Distance;
    d.p1 = 1;
    d.value = 10;
    const std::vector<Primitive> g{line(1, {0, 0}, {12, 0})};
    CHECK_EQ(dimensionText(d, g), std::string("10 mm"));
    d.value = 12.5;
    CHECK_EQ(dimensionText(d, g), std::string("12.5 mm"));
    d.driven = true;  // shows what it measures, in brackets
    CHECK_EQ(dimensionText(d, g), std::string("(12 mm)"));
    Constraint r;
    r.type = ConstraintType::Radius;
    r.p1 = 2;
    r.value = 6;
    CHECK_EQ(dimensionText(r, {}), std::string("R6 mm"));
    CHECK_NEAR(*parseDimensionValue("10", false), 10.0, 1e-12);
    CHECK_NEAR(*parseDimensionValue(" 12,5 mm", false), 12.5, 1e-12);
    CHECK_NEAR(*parseDimensionValue("R6", true), 6.0, 1e-12);
    CHECK_NEAR(*parseDimensionValue("\xC3\x98" "10", true), 5.0, 1e-12);  // Ø10 is a diameter
    CHECK(!parseDimensionValue("abc", false).has_value());
    CHECK(!parseDimensionValue("0", false).has_value());
    CHECK(!parseDimensionValue("", false).has_value());
    CHECK_NEAR(roundDimension(39.9673), 40.0, 1e-12);
}

TEST(Dimension, LengthDrivesTheLineKeepingTheShape) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    rectangle(doc);
    CHECK(ink.setDimension(1, 60.0) == InkController::DimensionResult::Ok);
    CHECK_NEAR(length(*doc.findPrimitive(1)), 60.0, 1e-4);
    for (const auto& c : doc.constraints()) CHECK(constraintError(doc.geometry(), c) < 1e-4);  // still a rectangle
    CHECK_NEAR(length(*doc.findPrimitive(3)), 60.0, 1e-3);  // the opposite side follows (horizontal + joins)
    // Setting it again changes the value; it doesn't add a second dimension.
    CHECK(ink.setDimension(1, 50.0) == InkController::DimensionResult::Ok);
    int n = 0;
    for (const auto& c : doc.constraints()) n += isDimension(c.type) ? 1 : 0;
    CHECK_EQ(n, 1);
    CHECK_NEAR(length(*doc.findPrimitive(1)), 50.0, 1e-4);
    CHECK(ink.undo());
    CHECK_NEAR(length(*doc.findPrimitive(1)), 60.0, 1e-4);
    CHECK(ink.undo());
    CHECK_NEAR(length(*doc.findPrimitive(1)), 40.0, 1e-9);
    CHECK(dimOn(doc, 1) == nullptr);
}

TEST(Dimension, RadiusDrivesArcsAndCircles) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    Primitive c = Primitive::circle({0, 0}, 10);
    c.id = 5;
    Primitive a = Primitive::arcThrough({50, 0}, {60, -10}, {70, 0});
    a.id = 6;
    doc.setGeometry({c, a}, {});
    CHECK(ink.setDimension(5, 25.0) == InkController::DimensionResult::Ok);
    CHECK_NEAR(doc.findPrimitive(5)->radius, 25.0, 1e-4);
    CHECK(ink.setDimension(6, 15.0) == InkController::DimensionResult::Ok);
    const Primitive* arc = doc.findPrimitive(6);
    CHECK_NEAR(arc->radius, 15.0, 1e-4);
    CHECK_NEAR(distance(arc->a, arc->centre), 15.0, 1e-3);  // its ends stay on it
    CHECK(dimOn(doc, 6)->type == ConstraintType::Radius);
}

TEST(Dimension, ConflictIsRefused) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    rectangle(doc);
    CHECK(ink.setDimension(1, 40.0) == InkController::DimensionResult::Ok);
    // The opposite side must equal the first (a rectangle): 70 can't hold.
    const auto before = doc.geometry();
    CHECK(ink.setDimension(3, 70.0) == InkController::DimensionResult::Conflict);
    CHECK(dimOn(doc, 3) == nullptr);  // nothing changed
    CHECK_NEAR(length(*doc.findPrimitive(1)), 40.0, 1e-4);
    CHECK(ink.setDimension(9, 10.0) == InkController::DimensionResult::Invalid);  // no such piece
    CHECK(ink.setDimension(1, -3.0) == InkController::DimensionResult::Invalid);
}

TEST(Dimension, DrivenOnlyReports) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    rectangle(doc);
    CHECK(ink.setDimension(1, 40.0) == InkController::DimensionResult::Ok);
    const ConstraintId id = dimOn(doc, 1)->id;
    CHECK(ink.toggleDimensionDriven(id));
    CHECK(dimOn(doc, 1)->driven);
    // Driven: dragging the corner changes the length, and the dimension follows.
    std::vector<Primitive> g = doc.geometry();
    DragSession d(g, doc.constraints(), Handle{1, HandleKind::End, {40, 0}}, {40, 0});
    d.moveTo({55, 0});
    d.finish();
    CHECK_NEAR(length(d.geometry()[0]), 55.0, 1e-3);
    doc.setGeometry(d.geometry(), doc.constraints());
    CHECK_EQ(dimensionText(*dimOn(doc, 1), doc.geometry()), std::string("(55 mm)"));
    // Driving again: it holds the size it has now; nothing moves.
    CHECK(ink.toggleDimensionDriven(id));
    CHECK(!dimOn(doc, 1)->driven);
    CHECK_NEAR(dimOn(doc, 1)->value, 55.0, 1e-3);
}

TEST(Dimension, LayoutForALength) {
    Constraint d;
    d.type = ConstraintType::Distance;
    d.p1 = 1;
    d.value = 40;
    d.dimOffset = {-8, 0};
    const std::vector<Primitive> g{line(1, {0, 0}, {40, 0})};
    const DimensionLayout L = layoutDimension(d, g, 3.0);
    CHECK(L.ok);
    CHECK_EQ(L.arrows.size(), static_cast<std::size_t>(2));
    CHECK_EQ(L.lines.size(), static_cast<std::size_t>(4));  // 2 extension lines + the dimension line in 2 parts
    CHECK_EQ(L.text, std::string("40 mm"));
    // The dimension line is 8 mm to the line's right side (y down: perp of +x is +y, so -8 is above).
    CHECK_NEAR(L.textCentre.y, -8.0, 1e-9);
    CHECK_NEAR(L.textCentre.x, 20.0, 1e-9);
    // Arrow tips sit on the extension lines, pointing outwards.
    CHECK_NEAR(L.arrows[0][0].x, 0.0, 1e-9);
    CHECK(L.arrows[0][1].x > L.arrows[0][0].x);
    CHECK_NEAR(L.arrows[1][0].x, 40.0, 1e-9);
    CHECK(L.arrows[1][1].x < L.arrows[1][0].x);
    // A short line: the text moves beside the dimension line.
    const std::vector<Primitive> s{line(1, {0, 0}, {5, 0})};
    const DimensionLayout Ls = layoutDimension(d, s, 3.0);
    CHECK_EQ(Ls.lines.size(), static_cast<std::size_t>(3));
    CHECK(Ls.textCentre.y < -8.0);
}

TEST(Dimension, LayoutForARadius) {
    Constraint r;
    r.type = ConstraintType::Radius;
    r.p1 = 2;
    r.value = 20;
    r.dimOffset = {1, 0};
    Primitive c = Primitive::circle({0, 0}, 20);
    c.id = 2;
    const DimensionLayout L = layoutDimension(r, {c}, 3.0);
    CHECK(L.ok);
    CHECK_EQ(L.dots.size(), static_cast<std::size_t>(1));  // . at the centre
    CHECK_EQ(L.arrows.size(), static_cast<std::size_t>(1));
    CHECK_NEAR(L.arrows[0][0].x, 20.0, 1e-9);  // ---->) the arrow tip on the circle
    CHECK_EQ(L.text, std::string("R20 mm"));
    CHECK(L.textCentre.x > 0 && L.textCentre.x < 20);
    // An arc: the leader points into its span even if asked to point elsewhere.
    Primitive a = Primitive::arcThrough({20, 0}, Vec2{std::sqrt(200.0), -std::sqrt(200.0)}, {0, -20});  // upper right quarter
    a.id = 2;
    r.dimOffset = {-1, 0};  // away from the arc
    const DimensionLayout La = layoutDimension(r, {a}, 3.0);
    CHECK(La.arrows[0][0].x > 0 && La.arrows[0][0].y < 0);
    CHECK_NEAR(distance(La.arrows[0][0], a.centre), 20.0, 1e-6);
}

TEST(Dimension, PickDragAndSave) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    rectangle(doc);
    ink.dimensionTextMm = 3.0;
    ink.handleRadiusMm = 2.0;
    CHECK(ink.setDimension(1, 40.0) == InkController::DimensionResult::Ok);
    const Constraint d = *dimOn(doc, 1);
    CHECK(d.dimOffset.x < 0);  // drawn on the outside of the rectangle (above it)
    const DimensionLayout L = layoutDimension(d, doc.geometry(), 3.0);
    CHECK(hitDimension(doc.constraints(), doc.geometry(), L.textCentre, 3.0, 0.5).has_value());
    CHECK(!hitDimension(doc.constraints(), doc.geometry(), {20, 10}, 3.0, 0.5).has_value());
    // Drag it further out with the pen in the Select tool: one undo step.
    ink.setTool(Tool::Select);
    PenEvent e;
    e.kind = PointerKind::Pen;
    e.pointerId = 1;
    e.hasPressure = true;
    e.pressure = 0.6;
    e.action = PenAction::Down;
    e.pos = L.textCentre;
    e.timeMs = 1;
    ink.handle(e);
    e.action = PenAction::Move;
    e.pos = L.textCentre + Vec2{0, -10};
    e.timeMs = 2;
    ink.handle(e);
    e.action = PenAction::Up;
    e.timeMs = 3;
    ink.handle(e);
    CHECK_NEAR(dimOn(doc, 1)->dimOffset.x, d.dimOffset.x - 10.0, 1e-6);
    CHECK_EQ(ink.selectedDimension(), d.id);
    CHECK(ink.undo());
    CHECK_NEAR(dimOn(doc, 1)->dimOffset.x, d.dimOffset.x, 1e-9);
    // Saved and loaded with its value, offset and driven flag.
    CHECK(ink.toggleDimensionDriven(d.id));
    const Document back = loadFromString(saveToString(doc));
    const Constraint* bd = dimOn(back, 1);
    CHECK(bd && bd->type == ConstraintType::Distance && bd->driven);
    CHECK_NEAR(bd->value, 40.0, 1e-6);
    CHECK_NEAR(bd->dimOffset.x, d.dimOffset.x, 1e-6);
    // Delete it.
    CHECK(ink.deleteDimension(d.id));
    CHECK(dimOn(doc, 1) == nullptr);
}

TEST(Dimension, RequestForTheSelectedPiece) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    rectangle(doc);
    ink.setTool(Tool::Select);
    ink.selectPrimitive(2);
    CHECK(ink.canDimensionSelected());
    ink.requestDimension();
    auto r = ink.takeDimensionRequest();
    CHECK(r && r->piece == 2 && r->existing == 0 && !r->radius);
    CHECK_NEAR(r->value, 20.0, 1e-9);  // starts at what it measures
    CHECK(!ink.takeDimensionRequest().has_value());
    // A spline takes no dimension.
    Primitive s = Primitive::spline({{0, 50}, {10, 60}, {20, 40}, {30, 50}});
    s.id = 9;
    doc.setGeometry({s}, {});
    ink.selectPrimitive(9);
    CHECK(!ink.canDimensionSelected());
}

// ---- Between two pieces ----

namespace {

Primitive circleAt(PrimitiveId id, Vec2 c, double r) {
    Primitive p = Primitive::circle(c, r);
    p.id = id;
    return p;
}

InkController::DimensionRequest pairRequest(PrimitiveId a, PointRef ra, PrimitiveId b, PointRef rb,
                                            ConstraintType kind, std::uint8_t axis = 0) {
    InkController::DimensionRequest r;
    r.piece = a;
    r.ref1 = ra;
    r.piece2 = b;
    r.ref2 = rb;
    r.kind = kind;
    r.axis = axis;
    return r;
}

const Constraint* pairDim(const Document& doc) {
    for (const auto& c : doc.constraints())
        if (c.type == ConstraintType::PairDistance || c.type == ConstraintType::Angle) return &c;
    return nullptr;
}

void tapAtPoint(InkController& ink, Vec2 p, double t) {
    PenEvent e;
    e.kind = PointerKind::Pen;
    e.pointerId = 1;
    e.hasPressure = true;
    e.pressure = 0.6;
    e.action = PenAction::Down;
    e.pos = p;
    e.timeMs = t;
    ink.handle(e);
    e.action = PenAction::Up;
    e.timeMs = t + 5;
    ink.handle(e);
}

}  // namespace

TEST(PairDimension, KindsFromWhatWasPicked) {
    const Primitive h1 = line(1, {0, 0}, {40, 0}), h2 = line(2, {0, 20}, {40, 20.5}), slant = line(3, {0, 0}, {30, 30});
    const Primitive c = circleAt(4, {80, 0}, 5);
    Primitive s = Primitive::spline({{0, 0}, {1, 1}, {2, 0}, {3, 1}});
    s.id = 5;
    CHECK(*pairDimensionKind(h1, h2) == ConstraintType::PairDistance);  // nearly parallel: apart
    CHECK(*pairDimensionKind(h1, slant) == ConstraintType::Angle);
    CHECK(*pairDimensionKind(h1, c) == ConstraintType::PairDistance);  // centre from the line
    CHECK(*pairDimensionKind(h1, PointRef::End, slant, PointRef::End) == ConstraintType::PairDistance);
    CHECK(!pairDimensionKind(h1, PointRef::Whole, h1, PointRef::Whole).has_value());
    CHECK(!pairDimensionKind(h1, PointRef::Start, h1, PointRef::Start).has_value());
    CHECK(pairDimensionKind(h1, PointRef::Start, h1, PointRef::End).has_value());  // a line's two ends: fine
    CHECK(!pairDimensionKind(h1, s).has_value());
    CHECK(pairDimensionKind(h1, PointRef::Whole, s, PointRef::End).has_value());  // a spline's end is a point
    CHECK(normalisePick(c, PointRef::Whole) == PointRef::Centre);
    CHECK_EQ(defaultAxis({0, 0}, {30, 1}), 1);
    CHECK_EQ(defaultAxis({0, 0}, {1, 30}), 2);
    CHECK_EQ(defaultAxis({0, 0}, {20, 20}), 0);
}

TEST(PairDimension, ParallelLinesApart) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    doc.setGeometry({line(1, {0, 0}, {40, 0}), line(2, {0, 20}, {40, 20})},
                    {cons(ConstraintType::Horizontal, 1), cons(ConstraintType::Horizontal, 2)});
    const auto r = pairRequest(1, PointRef::Whole, 2, PointRef::Whole, ConstraintType::PairDistance);
    CHECK(ink.setPairDimension(r, 30.0) == InkController::DimensionResult::Ok);
    const Primitive* a = doc.findPrimitive(1);
    const Primitive* b = doc.findPrimitive(2);
    CHECK_NEAR(std::fabs(b->a.y - a->a.y), 30.0, 1e-3);
    CHECK_NEAR(std::fabs(b->b.y - a->b.y), 30.0, 1e-3);  // still parallel
    const DimensionLayout L = layoutDimension(*pairDim(doc), doc.geometry(), 3.0);
    CHECK(L.ok);
    CHECK_EQ(L.arrows.size(), static_cast<std::size_t>(2));
    CHECK_EQ(L.text, std::string("30 mm"));
    CHECK(ink.undo());
    CHECK_NEAR(doc.findPrimitive(2)->a.y, 20.0, 1e-9);
    CHECK(pairDim(doc) == nullptr);
}

TEST(PairDimension, CentreFromALine) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    doc.setGeometry({line(1, {0, 0}, {40, 0}), circleAt(2, {20, 15}, 5)}, {cons(ConstraintType::Horizontal, 1)});
    const auto r = pairRequest(1, PointRef::Whole, 2, PointRef::Centre, ConstraintType::PairDistance);
    CHECK(ink.setPairDimension(r, 25.0) == InkController::DimensionResult::Ok);
    const Primitive* a = doc.findPrimitive(1);
    const Primitive* c = doc.findPrimitive(2);
    CHECK_NEAR(std::fabs(c->centre.y - a->a.y), 25.0, 1e-3);
    CHECK_NEAR(c->radius, 5.0, 1e-6);
    const DimensionLayout L = layoutDimension(*pairDim(doc), doc.geometry(), 3.0);
    CHECK(L.ok);
    CHECK_EQ(L.dots.size(), static_cast<std::size_t>(1));
}

TEST(PairDimension, PointToPointStraightHorizontalVertical) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    doc.setGeometry({line(1, {0, 0}, {40, 0}), circleAt(2, {70, 30}, 5)}, {});
    auto r = pairRequest(1, PointRef::End, 2, PointRef::Centre, ConstraintType::PairDistance, 0);
    CHECK(ink.setPairDimension(r, 50.0) == InkController::DimensionResult::Ok);
    CHECK_NEAR(distance(doc.findPrimitive(1)->b, doc.findPrimitive(2)->centre), 50.0, 1e-3);
    const ConstraintId id = pairDim(doc)->id;
    // Horizontal only: holds the horizontal distance it has now; nothing moves.
    const Vec2 centreBefore = doc.findPrimitive(2)->centre;
    CHECK(ink.cycleDimensionAxis(id));
    CHECK_EQ(pairDim(doc)->axis, 1);
    CHECK_NEAR(distance(doc.findPrimitive(2)->centre, centreBefore), 0.0, 1e-12);
    CHECK_NEAR(pairDim(doc)->value, std::fabs(doc.findPrimitive(2)->centre.x - doc.findPrimitive(1)->b.x), 1e-9);
    const DimensionLayout L = layoutDimension(*pairDim(doc), doc.geometry(), 3.0);
    CHECK(L.ok);
    CHECK_NEAR(L.arrows[0][0].y, L.arrows[1][0].y, 1e-9);  // the dimension line runs level
    // Setting a horizontal value moves only across.
    r.axis = 1;
    CHECK(ink.setPairDimension(r, 20.0) == InkController::DimensionResult::Ok);
    CHECK_NEAR(std::fabs(doc.findPrimitive(2)->centre.x - doc.findPrimitive(1)->b.x), 20.0, 1e-3);
    CHECK(ink.cycleDimensionAxis(id));
    CHECK_EQ(pairDim(doc)->axis, 2);
    const DimensionLayout V = layoutDimension(*pairDim(doc), doc.geometry(), 3.0);
    CHECK_NEAR(V.arrows[0][0].x, V.arrows[1][0].x, 1e-9);  // upright
    CHECK(ink.cycleDimensionAxis(id));
    CHECK_EQ(pairDim(doc)->axis, 0);
}

TEST(PairDimension, AngleAndTheOtherAngle) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    doc.setGeometry({line(1, {0, 0}, {40, 0}), line(2, {0, 0}, {30, 30})},
                    {cons(ConstraintType::Coincident, 1, PointRef::Start, 2, PointRef::Start),
                     cons(ConstraintType::Horizontal, 1)});
    Constraint probe;
    probe.type = ConstraintType::Angle;
    probe.p1 = 1;
    probe.p2 = 2;
    CHECK_NEAR(pairMeasure(*doc.findPrimitive(1), *doc.findPrimitive(2), probe), 45.0, 1e-9);
    const auto r = pairRequest(1, PointRef::Whole, 2, PointRef::Whole, ConstraintType::Angle);
    CHECK(ink.setPairDimension(r, 60.0) == InkController::DimensionResult::Ok);
    const Constraint d = *pairDim(doc);
    CHECK_NEAR(pairMeasure(*doc.findPrimitive(1), *doc.findPrimitive(2), d), 60.0, 1e-2);
    CHECK_EQ(dimensionText(d, doc.geometry()), std::string("60\xC2\xB0"));
    const DimensionLayout L = layoutDimension(d, doc.geometry(), 3.0);
    CHECK(L.ok);
    CHECK_EQ(L.arrows.size(), static_cast<std::size_t>(2));
    CHECK(L.lines.size() >= 8);  // the arc, in pieces
    // Text is upright: centred, never rotated (the layout has no angle for it).
    CHECK(L.textWidth > L.textHeight);
    // The other angle: the same lines, 120 degrees, nothing moves.
    const auto before = doc.geometry();
    CHECK(ink.flipDimensionAngle(d.id));
    const Constraint f = *pairDim(doc);
    CHECK(f.supplement);
    CHECK_NEAR(f.value, 120.0, 1e-9);
    CHECK_NEAR(pairMeasure(*doc.findPrimitive(1), *doc.findPrimitive(2), f), 120.0, 1e-2);
    CHECK(doc.geometry() == before);
    const DimensionLayout Lf = layoutDimension(f, doc.geometry(), 3.0);
    CHECK(Lf.ok);
    CHECK(Lf.textCentre.x < L.textCentre.x);  // swings round to the other side
    CHECK(ink.setPairDimension(r, 200.0) == InkController::DimensionResult::Invalid);
}

TEST(PairDimension, ConflictRefusedDrivenReportsAndSaves) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    rectangle(doc);  // 40 x 20
    const auto apart = pairRequest(1, PointRef::Whole, 3, PointRef::Whole, ConstraintType::PairDistance);
    CHECK(ink.setPairDimension(apart, 30.0) == InkController::DimensionResult::Ok);
    CHECK_NEAR(length(*doc.findPrimitive(2)), 30.0, 1e-3);  // the sides grew
    // The sides are the gap: a different side length can't hold.
    CHECK(ink.setDimension(2, 25.0) == InkController::DimensionResult::Conflict);
    CHECK_NEAR(length(*doc.findPrimitive(2)), 30.0, 1e-3);
    // Driven: reports, doesn't hold.
    const ConstraintId id = pairDim(doc)->id;
    CHECK(ink.toggleDimensionDriven(id));
    CHECK(ink.setDimension(2, 25.0) == InkController::DimensionResult::Ok);
    CHECK_EQ(dimensionText(*pairDim(doc), doc.geometry()), std::string("(25 mm)"));
    // Saved with what was picked.
    const Document back = loadFromString(saveToString(doc));
    const Constraint* bd = pairDim(back);
    CHECK(bd && bd->p1 == 1 && bd->p2 == 3 && bd->r1 == PointRef::Whole && bd->r2 == PointRef::Whole && bd->driven);
    // Driving again holds what it measures now.
    CHECK(ink.toggleDimensionDriven(id));
    CHECK_NEAR(pairDim(doc)->value, 25.0, 1e-3);
    Document d2;
    d2.setGeometry({line(1, {0, 0}, {40, 0}), circleAt(2, {70, 30}, 5)}, {});
    UndoStack u2;
    InkController k2(d2, u2);
    CHECK(k2.setPairDimension(pairRequest(1, PointRef::End, 2, PointRef::Centre, ConstraintType::PairDistance, 2), 25) ==
          InkController::DimensionResult::Ok);
    const Document b2 = loadFromString(saveToString(d2));
    CHECK(pairDim(b2) && pairDim(b2)->r1 == PointRef::End && pairDim(b2)->r2 == PointRef::Centre &&
          pairDim(b2)->axis == 2);
    Document d3;
    d3.setGeometry({line(1, {0, 0}, {40, 0}), line(2, {0, 0}, {30, 30})}, {});
    UndoStack u3;
    InkController k3(d3, u3);
    CHECK(k3.setPairDimension(pairRequest(1, PointRef::Whole, 2, PointRef::Whole, ConstraintType::Angle), 45) ==
          InkController::DimensionResult::Ok);
    CHECK(k3.flipDimensionAngle(pairDim(d3)->id));
    const Document b3 = loadFromString(saveToString(d3));
    CHECK(pairDim(b3) && pairDim(b3)->type == ConstraintType::Angle && pairDim(b3)->supplement);
    CHECK_NEAR(pairDim(b3)->value, 135.0, 1e-6);
}

TEST(PairDimension, PickingTheSecondPieceOrPoint) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    ink.handleRadiusMm = 2.0;
    doc.setGeometry({line(1, {0, 0}, {40, 0}), line(2, {0, 20}, {40, 20}), circleAt(3, {80, 50}, 5)}, {});
    ink.setTool(Tool::Select);
    // A piece, then "dimension to", then another piece: lines apart.
    tapAtPoint(ink, {20, 0.5}, 0);
    CHECK_EQ(ink.selectedPrimitive(), static_cast<PrimitiveId>(1));
    CHECK(ink.canStartPairDimension());
    ink.startPairDimension();
    CHECK(ink.pickingSecond());
    tapAtPoint(ink, {20, 20.5}, 20);
    CHECK(!ink.pickingSecond());
    auto r = ink.takeDimensionRequest();
    CHECK(r && r->piece == 1 && r->piece2 == 2 && r->kind == ConstraintType::PairDistance);
    if (r) CHECK_NEAR(r->value, 20.0, 1e-9);
    // A point (tap the end handle), then a circle: point to point, straight.
    tapAtPoint(ink, {20, 0.5}, 40);
    CHECK_EQ(ink.selectedPrimitive(), static_cast<PrimitiveId>(1));
    tapAtPoint(ink, {40, 0}, 60);
    ink.startPairDimension();
    tapAtPoint(ink, {85, 50}, 80);  // the circle's rim: the circle (its centre)
    r = ink.takeDimensionRequest();
    CHECK(r && r->ref1 == PointRef::End && r->ref2 == PointRef::Centre && r->axis == 0);
    if (r) CHECK_NEAR(r->value, roundDimension(distance({40, 0}, {80, 50})), 1e-9);
    // Tapping nothing stops.
    tapAtPoint(ink, {20, 0.5}, 100);
    ink.startPairDimension();
    CHECK(ink.pickingSecond());
    tapAtPoint(ink, {200, 200}, 120);
    CHECK(!ink.pickingSecond());
    CHECK(!ink.takeDimensionRequest().has_value());
    // And cancelling stops.
    tapAtPoint(ink, {20, 0.5}, 140);
    ink.startPairDimension();
    ink.cancelPairDimension();
    CHECK(!ink.pickingSecond());
}
