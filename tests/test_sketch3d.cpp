// 3D clean up: reading freehand 3D drawings into solids. Frank's two sample
// sheets are the regression set; synthetic drawings check the cases exactly.
#include <cmath>
#include <cstdio>

#include "pensketch/ellipse.h"
#include "pensketch/ink_controller.h"
#include "pensketch/sketch3d.h"
#include "pensketch/sketch_io.h"
#include "testing.h"

using namespace pensketch;

namespace {

Document sample(const char* name) { return loadFromFile(std::string(PENSKETCH_TEST_DATA) + "/" + name); }

// The strokes [from, to) of a sample: one drawn object.
std::vector<Body3D> readStrokes(const Document& d, std::size_t from, std::size_t to) {
    std::vector<Stroke> s(d.strokes().begin() + static_cast<long>(from), d.strokes().begin() + static_cast<long>(to));
    return interpret3D(s);
}

Vec3 sizeOf(const Body3D& b) {
    const Box3 bb = b.solid.bounds();
    return bb.max - bb.min;
}

void report(const char* what, const std::vector<Body3D>& r) {
    for (const auto& b : r) {
        const Vec3 s = sizeOf(b);
        std::printf("    %s: %s %.0f x %.0f x %.0f mm%s%s\n", what, b.name().c_str(), s.x, s.y, s.z,
                    b.axes.oblique ? " (oblique)" : "", b.holes ? " + hole" : "");
    }
    if (r.empty()) std::printf("    %s: nothing\n", what);
}

// A drawn line: points about 1 mm apart, with a little time between them.
Stroke lineStroke(Vec2 a, Vec2 b, StrokeId id) {
    Stroke s;
    s.id = id;
    const int n = std::max(2, static_cast<int>(distance(a, b)));
    for (int i = 0; i <= n; ++i) {
        StrokePoint p;
        p.pos = lerp(a, b, static_cast<double>(i) / n);
        p.timeMs = i * 8.0;
        s.points.push_back(p);
    }
    return s;
}

Stroke ellipseStroke(Vec2 c, double a, double b, double angle, StrokeId id, double from = 0, double sweep = 2 * kPi) {
    Ellipse2 e;
    e.centre = c;
    e.a = a;
    e.b = b;
    e.angle = angle;
    Stroke s;
    s.id = id;
    for (int i = 0; i <= 90; ++i) {
        StrokePoint p;
        const Vec2 q = e.pointAt(from + sweep * i / 90);
        p.pos = q;
        p.timeMs = i * 8.0;
        s.points.push_back(p);
    }
    return s;
}

// A box drawn with page directions for +X, +Y, +Z (page mm, y down), sizes
// x, y, z, visible edges only, seen from above at the front right.
std::vector<Stroke> boxDrawing(Vec2 o, Vec2 dx, Vec2 dy, Vec2 dz, double x, double y, double z) {
    // Corners: the near bottom corner is o; the visible faces are top, front (-y) and right (+x).
    auto P = [&](double i, double j, double k) { return o + dx * i + dy * j + dz * k; };
    const Vec2 b0 = P(0, 0, 0), b1 = P(x, 0, 0), b2 = P(x, y, 0);
    const Vec2 t0 = P(0, 0, z), t1 = P(x, 0, z), t2 = P(x, y, z), t3 = P(0, y, z);
    std::vector<Stroke> s;
    StrokeId id = 1;
    for (auto [a, b] : std::vector<std::pair<Vec2, Vec2>>{{b0, b1}, {b1, b2}, {b0, t0}, {b1, t1}, {b2, t2},
                                                          {t0, t1}, {t1, t2}, {t2, t3}, {t3, t0}})
        s.push_back(lineStroke(a, b, id++));
    return s;
}

const Vec2 isoX{0.866025, 0.5}, isoY{0.866025, -0.5}, upZ{0, -1};

}  // namespace

TEST(Ellipse, FitsFullAndPartEllipses) {
    std::vector<Vec2> pts;
    for (int i = 0; i < 60; ++i) {
        const double t = 2 * kPi * i / 60;
        pts.push_back(Vec2{30, 20} + Vec2{std::cos(0.4), std::sin(0.4)} * (25 * std::cos(t)) +
                      Vec2{-std::sin(0.4), std::cos(0.4)} * (9 * std::sin(t)));
    }
    auto f = fitEllipse(pts);
    CHECK(f.has_value());
    CHECK_NEAR(f->e.a, 25, 1e-6);
    CHECK_NEAR(f->e.b, 9, 1e-6);
    CHECK_NEAR(distance(f->e.centre, Vec2{30, 20}), 0, 1e-6);
    CHECK_NEAR(std::fabs(std::cos(f->e.angle - 0.4)), 1.0, 1e-9);
    CHECK(f->rms < 1e-6 && f->closed);
    // Half of it: the same ellipse, about half way round.
    std::vector<Vec2> half(pts.begin(), pts.begin() + 31);
    auto h = fitEllipse(half);
    CHECK(h && std::fabs(h->e.a - 25) < 1e-4 && !h->closed);
    CHECK_NEAR(h->sweep, kPi, 0.15);
    // Points on a line: no ellipse.
    std::vector<Vec2> line;
    for (int i = 0; i < 20; ++i) line.push_back({i * 1.0, i * 0.5});
    CHECK(!fitEllipse(line).has_value());
}

TEST(Sketch3D, SyntheticIsometricBox) {
    const auto r = interpret3D(boxDrawing({50, 150}, isoX, isoY, upZ, 40, 30, 20));
    CHECK_EQ(r.size(), std::size_t(1));
    if (r.empty()) return;
    CHECK(r[0].kind == BodyKind::Box);
    const Vec3 s = sizeOf(r[0]);
    CHECK_NEAR(s.x, 40, 0.5);
    CHECK_NEAR(s.y, 30, 0.5);
    CHECK_NEAR(s.z, 20, 0.5);
    CHECK(!r[0].axes.oblique);
    CHECK_EQ(r[0].visible.size(), std::size_t(9));  // what was drawn
    CHECK_EQ(r[0].hidden.size(), std::size_t(3));   // and the three edges behind
    CHECK_EQ(r[0].strokes.size(), std::size_t(9));
    CHECK_NEAR(r[0].solid.bounds().min.z, 0, 1e-9);  // on the ground
}

TEST(Sketch3D, SyntheticObliqueBoxCavalierAndCabinet) {
    const Vec2 back{0.707107, -0.707107};
    const auto strokes = boxDrawing({50, 150}, {1, 0}, back, upZ, 40, 30, 20);
    const auto r = interpret3D(strokes);
    CHECK_EQ(r.size(), std::size_t(1));
    if (r.empty()) return;
    CHECK(r[0].axes.oblique);
    CHECK_NEAR(sizeOf(r[0]).y, 30, 0.5);  // cavalier: the depth as drawn
    const auto cab = cabinetVersion(strokes, r[0]);
    CHECK(cab.has_value());
    if (cab) CHECK_NEAR(sizeOf(*cab).y, 60, 1.0);  // cabinet: drawn at half depth, so twice as deep
    // Not oblique: no cabinet reading.
    const auto iso = interpret3D(boxDrawing({50, 150}, isoX, isoY, upZ, 40, 30, 20));
    CHECK(!iso.empty() && !cabinetVersion(boxDrawing({50, 150}, isoX, isoY, upZ, 40, 30, 20), iso[0]).has_value());
}

TEST(Sketch3D, SyntheticCylinderAndWedge) {
    // An upright cylinder: the top ellipse, two sides, the front of the bottom.
    std::vector<Stroke> c{ellipseStroke({100, 50}, 20, 8, 0, 1), lineStroke({80, 50}, {80, 100}, 2),
                          lineStroke({120, 50}, {120, 100}, 3), ellipseStroke({100, 100}, 20, 8, 0, 4, 0, kPi)};
    auto r = interpret3D(c);
    CHECK_EQ(r.size(), std::size_t(1));
    if (!r.empty()) {
        CHECK(r[0].kind == BodyKind::Cylinder);
        CHECK_NEAR(r[0].solid.radius, 20, 0.5);
        CHECK_NEAR(r[0].solid.height, 50, 0.5);
        CHECK(distance(r[0].solid.axis, Vec3{0, 0, 1}) < 1e-9);
    }
    // A wedge (a triangular prism standing up): triangle on top, sides down.
    const Vec2 back{0.707107, -0.707107};
    auto P = [&](double x, double y, double z) { return Vec2{200, 150} + Vec2{1, 0} * x + back * y + upZ * z; };
    std::vector<Stroke> w{lineStroke(P(0, 0, 15), P(40, 0, 15), 1), lineStroke(P(40, 0, 15), P(0, 40, 15), 2),
                          lineStroke(P(0, 40, 15), P(0, 0, 15), 3), lineStroke(P(0, 0, 0), P(0, 0, 15), 4),
                          lineStroke(P(40, 0, 0), P(40, 0, 15), 5), lineStroke(P(0, 0, 0), P(40, 0, 0), 6)};
    r = interpret3D(w);
    CHECK_EQ(r.size(), std::size_t(1));
    if (!r.empty()) {
        CHECK(r[0].kind == BodyKind::Extrusion);
        CHECK_EQ(r[0].solid.faces.size(), std::size_t(5));
        const Vec3 s = sizeOf(r[0]);
        CHECK_NEAR(s.x, 40, 0.5);
        CHECK_NEAR(s.y, 40, 0.5);
        CHECK_NEAR(s.z, 15, 0.5);
    }
}

TEST(Sketch3D, FlatDrawingsAreNot3D) {
    // A rectangle on the page: no third direction, nothing made.
    std::vector<Stroke> rect{lineStroke({0, 0}, {40, 0}, 1), lineStroke({40, 0}, {40, 30}, 2),
                             lineStroke({40, 30}, {0, 30}, 3), lineStroke({0, 30}, {0, 0}, 4)};
    CHECK(interpret3D(rect).empty());
    // A lone circle, a scribble of lines, a tap: nothing either.
    CHECK(interpret3D({ellipseStroke({50, 50}, 20, 20, 0, 1)}).empty());
    CHECK(interpret3D({lineStroke({0, 0}, {30, 5}, 1), lineStroke({50, 50}, {60, 90}, 2)}).empty());
    CHECK(interpret3D({lineStroke({5, 5}, {5.5, 5.2}, 1)}).empty());
}

TEST(Sketch3D, FranksFirstSamples) {
    const Document d = sample("frank_3d_samples.json");
    std::printf("  frank_3d_samples.json\n");
    // The cube, drawn isometric.
    auto r = readStrokes(d, 0, 9);
    report("cube", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Box && !r[0].axes.oblique);
    if (r.size() == 1) {
        const Vec3 s = sizeOf(r[0]);
        const double m = (s.x + s.y + s.z) / 3;
        for (double v : {s.x, s.y, s.z}) CHECK(std::fabs(v - m) < 0.3 * m);  // about cube-shaped
    }
    // The smaller cube, oblique: about as deep (cavalier) as half its width.
    r = readStrokes(d, 9, 15);
    report("oblique cube", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Box && r[0].axes.oblique);
    if (r.size() == 1) CHECK(sizeOf(r[0]).y > 15 && sizeOf(r[0]).y < 35);
    // The upright cylinder.
    r = readStrokes(d, 15, 19);
    report("cylinder", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Cylinder);
    if (r.size() == 1) {
        CHECK(r[0].solid.radius > 18 && r[0].solid.radius < 27);
        CHECK(r[0].solid.height > 45 && r[0].solid.height < 62);
        CHECK(r[0].solid.axis.z > 0.99);
    }
    // The long box, oblique: much longer going back than across.
    r = readStrokes(d, 19, 29);
    report("long box", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Box);
    if (r.size() == 1) CHECK(sizeOf(r[0]).y > 3 * sizeOf(r[0]).x);
    // The wedge: a triangular prism.
    r = readStrokes(d, 29, 31);
    report("wedge", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Extrusion);
    if (r.size() == 1) CHECK_EQ(r[0].solid.faces.size(), std::size_t(5));
    // And the whole sheet at once: five bodies.
    CHECK_EQ(interpret3D(d.strokes()).size(), std::size_t(5));
}

TEST(Sketch3D, FranksSecondSamples) {
    const Document d = sample("frank_3d_samples2.json");
    std::printf("  frank_3d_samples2.json\n");
    // The L block: an L-shaped outline on top, extruded down.
    auto r = readStrokes(d, 0, 5);
    report("L block", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Extrusion);
    if (r.size() == 1) CHECK_EQ(r[0].solid.faces.size(), std::size_t(8));  // six sides, top and bottom
    // The step (an L lying down).
    r = readStrokes(d, 5, 14);
    report("step", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Extrusion);
    if (r.size() == 1) CHECK_EQ(r[0].solid.faces.size(), std::size_t(8));
    // The box with a hole in its top.
    r = readStrokes(d, 14, 23);
    report("box with hole", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Box);
    if (r.size() == 1) CHECK(r[0].holes >= 1);
    // The plate with a hole: thin.
    r = readStrokes(d, 23, 31);
    report("plate with hole", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Box);
    if (r.size() == 1) {
        const Vec3 s = sizeOf(r[0]);
        CHECK(s.z < 0.25 * std::min(s.x, s.y));
        CHECK(r[0].holes >= 1);
    }
    // The lying cylinder: along X, its end drawn in the same stroke as its top.
    r = readStrokes(d, 31, 33);
    report("lying cylinder", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Cylinder);
    if (r.size() == 1) {
        CHECK(std::fabs(r[0].solid.axis.x) > 0.99);
        CHECK(r[0].solid.height > 55 && r[0].solid.height < 85);
    }
    // The cube with a hole.
    r = readStrokes(d, 33, 42);
    report("cube with hole", r);
    CHECK(r.size() == 1 && r[0].kind == BodyKind::Box);
    CHECK_EQ(interpret3D(d.strokes()).size(), std::size_t(6));
}

TEST(Sketch3D, CleanUp3DSuggestToggleAcceptUndo) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    const Vec2 back{0.707107, -0.707107};
    for (auto& s : boxDrawing({50, 150}, {1, 0}, back, upZ, 40, 30, 20)) {
        s.id = 0;
        doc.add(s);
    }
    CHECK_EQ(ink.cleanUp3D(), 1);
    CHECK_EQ(ink.suggestions3d().size(), std::size_t(1));
    const Vec2 label = ink.suggestions3d()[0].body.labelAt;
    // A tap on the label: half depth (it's oblique), again: off, again: on.
    CHECK(ink.tapAt(label + Vec2{0.3, 0}));
    CHECK_EQ(ink.suggestions3d()[0].state, 1);
    CHECK(ink.toggleSuggestion3DAt(label));
    CHECK_EQ(ink.suggestions3d()[0].state, 2);
    CHECK(ink.toggleSuggestion3DAt(label));
    CHECK_EQ(ink.suggestions3d()[0].state, 0);
    CHECK(!ink.toggleSuggestion3DAt(label + Vec2{50, 50}));
    CHECK_EQ(ink.acceptSuggestions(), 1);
    CHECK(ink.takeAccepted3D());
    CHECK(!ink.takeAccepted3D());
    CHECK_EQ(doc.solids().size(), std::size_t(1));
    for (const auto& s : doc.strokes()) CHECK(s.solid == doc.solids()[0].id);  // read, so faded
    // Read strokes aren't read again.
    CHECK_EQ(ink.cleanUp3D(), 0);
    // One undo step takes back the solid and the marks; saved strokes keep their mark.
    const Document back2 = loadFromString(saveToString(doc));
    CHECK(back2.strokes()[0].solid == doc.solids()[0].id);
    CHECK(ink.undo());
    CHECK(doc.solids().empty());
    for (const auto& s : doc.strokes()) CHECK(s.solid == 0);
    // Esc drops them.
    CHECK_EQ(ink.cleanUp3D(), 1);
    ink.dismissSuggestions();
    CHECK(ink.suggestions3d().empty());
}
