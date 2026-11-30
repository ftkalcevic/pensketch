#include <cstdio>
#include <filesystem>
#include <fstream>

#include "pensketch/sketch_io.h"
#include "testing.h"

using namespace pensketch;

namespace {
Document sample() {
    Document d;
    Stroke a;
    a.style.widthMm = 0.8;
    a.style.color = Color{1.f, 0.f, 0.f, 1.f};
    a.points = {{{1.0, 2.0}, 0.0, 0.25, 10.0, -5.0}, {{3.5, 4.25}, 7.5, 0.75, 12.0, -4.0}};
    d.add(a);
    Stroke b;
    b.points = {{{-10.125, 0.001}, 0.0, 1.0, 0.0, 0.0}};
    d.add(b);
    return d;
}

// Colours go through 8-bit hex, so compare them that way.
bool sameStroke(const Stroke& a, const Stroke& b) {
    return a.id == b.id && a.points == b.points && a.style.widthMm == b.style.widthMm &&
           a.style.color.toHex() == b.style.color.toHex();
}

std::filesystem::path tempPath(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}
}  // namespace

TEST(SketchIO, RoundTripThroughString) {
    const Document d = sample();
    const Document back = loadFromString(saveToString(d));
    CHECK_EQ(back.size(), d.size());
    for (std::size_t i = 0; i < d.size(); ++i) CHECK(sameStroke(back.strokes()[i], d.strokes()[i]));
}

TEST(SketchIO, HeaderFields) {
    const json::Value v = documentToJson(sample());
    CHECK_EQ(v.find("format")->asString(), std::string("pensketch"));
    CHECK_NEAR(v.find("version")->asNumber(), kSingleSketchFormatVersion, 0);  // one sketch: the version 7 layout
    CHECK_EQ(v.find("units")->find("length")->asString(), std::string("mm"));
    CHECK_EQ(v.find("pointFields")->asArray().size(), std::size_t(6));
}

TEST(SketchIO, RoundsToSensibleResolution) {
    Document d;
    Stroke s;
    s.points = {{{1.23456789, 0}, 0.123456, 0.333333333, 0, 0}};
    d.add(s);
    const Document back = loadFromString(saveToString(d));
    CHECK_NEAR(back.strokes()[0].points[0].pos.x, 1.235, 1e-12);
    CHECK_NEAR(back.strokes()[0].points[0].pressure, 0.3333, 1e-12);
    CHECK_NEAR(back.strokes()[0].points[0].timeMs, 0.12, 1e-12);
}

TEST(SketchIO, ReadsReorderedAndMissingFields) {
    const char* text = R"({"format":"pensketch","version":1,
        "pointFields":["y","x","extra"],
        "strokes":[{"points":[[2,1,99]]}]})";
    const Document d = loadFromString(text);
    CHECK_EQ(d.size(), std::size_t(1));
    const auto& p = d.strokes()[0].points[0];
    CHECK_NEAR(p.pos.x, 1, 0);
    CHECK_NEAR(p.pos.y, 2, 0);
    CHECK_NEAR(p.pressure, 0.5, 0);  // default
    CHECK(d.strokes()[0].id != 0);   // id assigned
}

TEST(SketchIO, RejectsWrongFiles) {
    CHECK_THROWS(loadFromString("not json"), SketchFormatError);
    CHECK_THROWS(loadFromString("[]"), SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"other","version":1,"strokes":[]})"), SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":99,"strokes":[]})"), SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":1})"), SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":1,"strokes":[{"points":[["a",1]]}]})"),
                 SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":1,"strokes":[{"points":[[1]]}]})"),
                 SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":1,"strokes":[{"color":"red","points":[]}]})"),
                 SketchFormatError);
}

TEST(SketchIO, DuplicateIdsRenumbered) {
    const char* text = R"({"format":"pensketch","version":1,
        "strokes":[{"id":4,"points":[[0,0]]},{"id":4,"points":[[1,1]]}]})";
    const Document d = loadFromString(text);
    CHECK_EQ(d.strokes()[0].id, StrokeId(4));
    CHECK(d.strokes()[1].id != StrokeId(4));
}

TEST(SketchIO, EmptyDocument) {
    const Document back = loadFromString(saveToString(Document{}));
    CHECK(back.empty());
}

TEST(SketchIO, FileRoundTrip) {
    const auto path = tempPath("pensketch_test_roundtrip.json");
    const Document d = sample();
    saveToFile(d, path);
    CHECK(std::filesystem::exists(path));
    CHECK(!std::filesystem::exists(std::filesystem::path(path).concat(".tmp")));
    const Document back = loadFromFile(path);
    CHECK_EQ(back.size(), d.size());
    CHECK(sameStroke(back.strokes()[0], d.strokes()[0]));
    // Saving again overwrites.
    saveToFile(Document{}, path);
    CHECK(loadFromFile(path).empty());
    std::filesystem::remove(path);
}

TEST(SketchIO, MissingFileThrows) {
    CHECK_THROWS(loadFromFile(tempPath("pensketch_does_not_exist.json")), std::runtime_error);
}

namespace {
Document withGeometry() {
    Document d = sample();
    const StrokeId s = d.strokes()[0].id;
    Primitive ln = Primitive::line({1, 2}, {3.5, 4.25});
    ln.source = s;
    Primitive arc = Primitive::arcThrough({10, 0}, {7.0711, 7.0711}, {0, 10});
    arc.source = s;
    Primitive circ = Primitive::circle({-5, -5}, 2.5);
    d.setGeometry({ln, arc, circ}, {});
    Constraint h;
    h.type = ConstraintType::Horizontal;
    h.p1 = d.geometry()[0].id;
    Constraint t;
    t.type = ConstraintType::Tangent;
    t.p1 = d.geometry()[0].id;
    t.r1 = PointRef::End;
    t.p2 = d.geometry()[1].id;
    t.r2 = PointRef::Start;
    d.setGeometry(d.geometry(), {h, t});
    return d;
}
}  // namespace

TEST(SketchIO, GeometryRoundTrip) {
    const Document d = withGeometry();
    const Document back = loadFromString(saveToString(d));
    CHECK_EQ(back.geometry().size(), std::size_t(3));
    for (std::size_t i = 0; i < 3; ++i) {
        const Primitive &a = d.geometry()[i], &b = back.geometry()[i];
        CHECK(a.kind == b.kind);
        CHECK_EQ(a.id, b.id);
        CHECK_EQ(a.source, b.source);
        CHECK_NEAR(distance(a.a, b.a), 0, 1e-4);
        CHECK_NEAR(distance(a.b, b.b), 0, 1e-4);
        CHECK_NEAR(distance(a.centre, b.centre), 0, 1e-4);
        CHECK_NEAR(a.radius, b.radius, 1e-4);
        CHECK(a.ccw == b.ccw);
    }
    CHECK_EQ(back.constraints().size(), std::size_t(2));
    CHECK(back.constraints()[1] == d.constraints()[1]);
}

TEST(SketchIO, ReadsVersion1Files) {
    const char* text = R"({"format":"pensketch","version":1,"strokes":[{"points":[[0,0],[1,1]]}]})";
    const Document d = loadFromString(text);
    CHECK_EQ(d.size(), std::size_t(1));
    CHECK(d.geometry().empty());
}

TEST(SketchIO, DropsConstraintsOnMissingGeometry) {
    const char* text = R"({"format":"pensketch","version":2,"strokes":[],
        "geometry":[{"id":1,"type":"line","start":[0,0],"end":[1,0]}],
        "constraints":[{"id":1,"type":"horizontal","p1":1},{"id":2,"type":"parallel","p1":1,"p2":7}]})";
    const Document d = loadFromString(text);
    CHECK_EQ(d.constraints().size(), std::size_t(1));
}

TEST(SketchIO, RejectsBadGeometry) {
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":2,"strokes":[],"geometry":[{"type":"spline"}]})"),
                 SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":2,"strokes":[],"geometry":[{"type":"line","start":[0]}]})"),
                 SketchFormatError);
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":2,"strokes":[],"constraints":[{"type":"wobbly","p1":1}]})"),
                 SketchFormatError);
}
