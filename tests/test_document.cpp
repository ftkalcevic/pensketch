#include "pensketch/document.h"
#include "testing.h"

using namespace pensketch;

namespace {
Stroke line(double x0, double y0, double x1, double y1) {
    Stroke s;
    s.points = {{{x0, y0}}, {{x1, y1}}};
    return s;
}
}  // namespace

TEST(Document, AddAssignsIncreasingIds) {
    Document d;
    const auto a = d.add(line(0, 0, 1, 1));
    const auto b = d.add(line(0, 0, 2, 2));
    CHECK(a != 0);
    CHECK(b > a);
    CHECK_EQ(d.size(), std::size_t(2));
    CHECK(d.find(a) != nullptr);
    CHECK(d.find(999) == nullptr);
}

TEST(Document, AddKeepsGivenIdAndAdvancesCounter) {
    Document d;
    Stroke s = line(0, 0, 1, 1);
    s.id = 50;
    CHECK_EQ(d.add(s), StrokeId(50));
    CHECK_EQ(d.add(line(0, 0, 1, 1)), StrokeId(51));
}

TEST(Document, RemoveReturnsStrokeAndIndex) {
    Document d;
    d.add(line(0, 0, 1, 1));
    const auto b = d.add(line(0, 0, 2, 2));
    d.add(line(0, 0, 3, 3));
    auto r = d.remove(b);
    CHECK(r.has_value());
    CHECK_EQ(r->index, std::size_t(1));
    CHECK_EQ(r->stroke.id, b);
    CHECK_EQ(d.size(), std::size_t(2));
    CHECK(!d.remove(b).has_value());
}

TEST(Document, InsertAtRestoresOrder) {
    Document d;
    const auto a = d.add(line(0, 0, 1, 1));
    const auto b = d.add(line(0, 0, 2, 2));
    const auto c = d.add(line(0, 0, 3, 3));
    auto r = d.remove(b);
    d.insertAt(r->index, r->stroke);
    CHECK_EQ(d.strokes()[0].id, a);
    CHECK_EQ(d.strokes()[1].id, b);
    CHECK_EQ(d.strokes()[2].id, c);
    Stroke extra = line(0, 0, 1, 1);
    extra.id = 77;
    d.insertAt(100, extra);  // past the end: appended
    CHECK_EQ(d.strokes().back().id, StrokeId(77));
}

TEST(Document, InsertAtRejectsZeroId) {
    Document d;
    CHECK_THROWS(d.insertAt(0, Stroke{}), std::invalid_argument);
}

TEST(Document, RevisionChangesOnEdits) {
    Document d;
    const auto r0 = d.revision();
    const auto id = d.add(line(0, 0, 1, 1));
    CHECK(d.revision() > r0);
    const auto r1 = d.revision();
    d.remove(id);
    CHECK(d.revision() > r1);
}

TEST(Document, ReplaceAllAssignsMissingIds) {
    Document d;
    std::vector<Stroke> v(3);
    v[0].id = 10;
    d.replaceAll(v);
    CHECK_EQ(d.strokes()[0].id, StrokeId(10));
    CHECK(d.strokes()[1].id > 10);
    CHECK(d.strokes()[2].id > d.strokes()[1].id);
    CHECK(d.add(Stroke{}) > d.strokes()[2].id);
}

TEST(Document, TakeAllEmpties) {
    Document d;
    d.add(line(0, 0, 1, 1));
    auto all = d.takeAll();
    CHECK_EQ(all.size(), std::size_t(1));
    CHECK(d.empty());
}

TEST(Document, Bounds) {
    Document d;
    CHECK(d.bounds().empty());
    d.add(line(0, 0, 1, 1));
    d.add(line(-5, 2, 3, 8));
    const Rect r = d.bounds();
    CHECK_NEAR(r.minX, -5, 0);
    CHECK_NEAR(r.maxY, 8, 0);
}

TEST(Document, RemovingStrokeRemovesItsGeometryAndConstraints) {
    Document d;
    const auto a = d.add(line(0, 0, 10, 0));
    const auto b = d.add(line(10, 0, 10, 10));
    Primitive pa = Primitive::line({0, 0}, {10, 0});
    pa.source = a;
    Primitive pb = Primitive::line({10, 0}, {10, 10});
    pb.source = b;
    d.setGeometry({pa, pb}, {});
    Constraint c;
    c.type = ConstraintType::Coincident;
    c.p1 = d.geometry()[0].id;
    c.r1 = PointRef::End;
    c.p2 = d.geometry()[1].id;
    Constraint h;
    h.type = ConstraintType::Horizontal;
    h.p1 = d.geometry()[0].id;
    d.setGeometry(d.geometry(), {c, h});
    CHECK(d.isConverted(a));

    auto r = d.remove(a);
    CHECK(r.has_value());
    CHECK_EQ(r->primitives.size(), std::size_t(1));
    CHECK_EQ(r->constraints.size(), std::size_t(2));
    CHECK_EQ(d.geometry().size(), std::size_t(1));
    CHECK(d.constraints().empty());
    CHECK(!d.isConverted(a));

    d.restore(*r);
    CHECK_EQ(d.strokes()[0].id, a);
    CHECK_EQ(d.geometry().size(), std::size_t(2));
    CHECK_EQ(d.constraints().size(), std::size_t(2));
    CHECK(d.constraints()[0].type == ConstraintType::Coincident);
}

TEST(Document, SetGeometryAssignsIds) {
    Document d;
    d.setGeometry({Primitive::line({0, 0}, {1, 0}), Primitive::circle({0, 0}, 1)}, {});
    CHECK(d.geometry()[0].id != 0);
    CHECK(d.geometry()[1].id != d.geometry()[0].id);
    CHECK(d.findPrimitive(d.geometry()[1].id) != nullptr);
    CHECK(d.newPrimitiveId() > d.geometry()[1].id);
}

TEST(Document, TakeAllClearsGeometry) {
    Document d;
    d.add(line(0, 0, 1, 1));
    d.setGeometry({Primitive::line({0, 0}, {1, 1})}, {});
    d.takeAll();
    CHECK(d.geometry().empty());
}
