// 3D clean up read against the view the ink was drawn in: boxes, an L block
// and a cylinder projected through several cameras (with wobble) must come
// back at their true sizes, along the world axes, in the right place; then
// rest on the ground and turn into a sketch plus an extrude.
#include <cmath>
#include <map>

#include "pensketch/camera3d.h"
#include "pensketch/plane.h"
#include "pensketch/profile.h"
#include "pensketch/regenerate.h"
#include "pensketch/sketch3d.h"
#include "pensketch/sketch_io.h"
#include "pensketch/solid.h"
#include "testing.h"

using namespace pensketch;

namespace {

struct Cam {
    const char* name;
    double yawDeg, pitchDeg;
    bool perspective;
};

const Cam kCams[] = {
    {"iso", -45, 35.264, false},
    {"turned 30", -15, 35.264, false},
    {"turned 60", 15, 30, false},
    {"turned -30", -75, 30, false},
    {"high", -30, 60, false},
    {"perspective", -45, 35.264, true},
};

Camera3D camera(const Cam& c, Vec3 target) {
    Camera3D cam;
    cam.centre = {500, 400};
    cam.viewportHeight = 800;
    cam.yaw = c.yawDeg * kPi / 180;
    cam.pitch = c.pitchDeg * kPi / 180;
    cam.target = target;
    cam.scale = 3.0;
    cam.syncScaleAndDistance(true);
    cam.perspective = c.perspective;
    if (c.perspective) {  // far enough that one object is nearly parallel
        cam.distance = 1200;
        cam.syncScaleAndDistance(false);
    }
    return cam;
}

// World point -> ink (sketch mm on the screen plane), through the camera.
Vec2 inkOf(const Camera3D& cam, const Plane& pl, Vec3 p) {
    if (!cam.perspective) return pl.worldToSketch(p);
    const auto q = screenToSketch(cam, pl, cam.project(p).screen);
    return q ? *q : Vec2{};
}

double wobble(int& seed) {
    seed = seed * 1103515245 + 12345;
    return ((seed >> 8) % 1000) / 1000.0 - 0.5;  // -0.5 .. 0.5
}

// A stroke along a line on the page, hand-drawn: wobble and a little overshoot.
Stroke strokeAlong(Vec2 a, Vec2 b, int& seed, StrokeId id) {
    Stroke s;
    s.id = id;
    const double len = distance(a, b);
    const int n = std::max(8, static_cast<int>(len));
    const Vec2 d = normalized(b - a), side{-d.y, d.x};
    const double phase = 3.0 * (wobble(seed) + 0.5);
    for (int i = 0; i <= n; ++i) {
        const double t = -0.02 + 1.04 * i / n;
        StrokePoint p;
        p.pos = a + (b - a) * t + side * (0.4 * std::sin(2 * kPi * t * len / 15.0 + phase));  // a slow hand wobble
        p.timeMs = i * 8.0;
        p.pressure = 0.5;
        s.points.push_back(p);
    }
    return s;
}

// The visible edges of a polyhedron drawn as ink.
std::vector<Stroke> inkOfSolid(const Solid& solid, const Camera3D& cam, const Plane& pl, int seed) {
    const Vec3 toViewer = -cam.forward();
    std::map<std::pair<int, int>, bool> seen;
    for (const auto& f : solid.faces) {
        Vec3 n{0, 0, 0};
        for (std::size_t i = 0; i < f.size(); ++i) {
            const Vec3 a = solid.vertices[static_cast<std::size_t>(f[i])];
            const Vec3 b = solid.vertices[static_cast<std::size_t>(f[(i + 1) % f.size()])];
            n.x += (a.y - b.y) * (a.z + b.z);
            n.y += (a.z - b.z) * (a.x + b.x);
            n.z += (a.x - b.x) * (a.y + b.y);
        }
        const bool front = dot(n, toViewer) > 1e-9;
        for (std::size_t i = 0; i < f.size(); ++i) {
            const int a = f[i], b = f[(i + 1) % f.size()];
            auto& v = seen[{std::min(a, b), std::max(a, b)}];
            v = v || front;
        }
    }
    std::vector<Stroke> out;
    StrokeId id = 1;
    for (const auto& [e, visible] : seen)
        if (visible)
            out.push_back(strokeAlong(inkOf(cam, pl, solid.vertices[static_cast<std::size_t>(e.first)]),
                                      inkOf(cam, pl, solid.vertices[static_cast<std::size_t>(e.second)]), seed, id++));
    return out;
}

// The closest the line through p along dir comes to q.
double lineDistance(Vec3 p, Vec3 dir, Vec3 q) {
    const Vec3 d = q - p;
    return length(d - dir * dot(d, dir));
}

Interpret3DOptions viewOptions(const Plane& pl) {
    Interpret3DOptions o;
    o.view = viewAxesFor(pl);
    return o;
}

std::optional<double> hitGround(const Ray3& r) {
    if (std::fabs(r.dir.z) < 1e-9) return std::nullopt;
    const double t = -r.origin.z / r.dir.z;
    return t >= 0 ? std::optional<double>(t) : std::nullopt;
}

}  // namespace

TEST(View3D, ViewAxesAreTheWorldAxesOnTheScreen) {
    Camera3D cam = camera(kCams[0], {0, 0, 0});
    const ViewAxes v = viewAxesFor(Plane::facing(cam));
    CHECK(v.usable());
    // Isometric: all three axes equally foreshortened; Z straight up the page.
    for (double k : v.k) CHECK_NEAR(k, std::sqrt(2.0 / 3.0), 1e-4);
    CHECK_NEAR(v.dir[2].x, 0.0, 1e-9);
    CHECK_NEAR(v.dir[2].y, -1.0, 1e-9);  // up the page is -y in sketch mm
    // Front view: Y points at you, so depth along it can't be read.
    cam.setView(Camera3D::StandardView::Front);
    const ViewAxes f = viewAxesFor(Plane::facing(cam));
    CHECK(!f.usable());
    CHECK_EQ(f.shortest, 1);
}

TEST(View3D, BoxesComeBackAtTrueSizeAndPlace) {
    const Vec3 lo{10, -20, 0}, hi{50, 10, 20};  // 40 x 30 x 20 on the ground
    const Solid truth = Solid::box(lo, hi);
    for (const Cam& c : kCams) {
        const Camera3D cam = camera(c, {30, -5, 10});
        const Plane pl = Plane::facing(cam);
        const auto ink = inkOfSolid(truth, cam, pl, 7);
        std::string note;
        auto bodies = interpret3D(ink, viewOptions(pl), false, &note);
        CHECK_EQ(bodies.size(), std::size_t(1));
        if (bodies.size() != 1) {
            std::cerr << "  camera " << c.name << ": " << bodies.size() << " bodies\n";
            continue;
        }
        Body3D& b = bodies[0];
        CHECK(b.fromView);
        CHECK(b.kind == BodyKind::Box);
        const Box3 bb = b.solid.bounds();
        const double tolSize = c.perspective ? 2.5 : 1.01;
        CHECK_NEAR(bb.max.x - bb.min.x, 40.0, tolSize);
        CHECK_NEAR(bb.max.y - bb.min.y, 30.0, tolSize);
        CHECK_NEAR(bb.max.z - bb.min.z, 20.0, tolSize);
        // Sizes on the 0.5 mm grid.
        CHECK_NEAR(std::remainder(bb.max.x - bb.min.x, 0.5), 0.0, 1e-6);
        CHECK(note.find("view") != std::string::npos);
        // Where it was drawn: on the same line of sight as the true box.
        const Vec3 toViewer = -cam.forward();
        CHECK(lineDistance(bb.min, toViewer, lo) < (c.perspective ? 4.0 : 1.5));
        // Rested on the ground, it is where the true box is.
        CHECK(restBody(b, *viewOptions(pl).view, hitGround));
        const Box3 rb = b.solid.bounds();
        CHECK_NEAR(rb.min.z, 0.0, 1e-6);
        CHECK(distance(rb.min, lo) < (c.perspective ? 4.0 : 1.5));
        if (distance(rb.min, lo) >= 1.5) std::cerr << "  camera " << c.name << ": min corner off by " << distance(rb.min, lo) << "\n";
    }
}

TEST(View3D, LBlockAndCylinderThroughSeveralViews) {
    // An L outline in XY, 12 high.
    const Solid l = Solid::prism({{0, 0}, {50, 0}, {50, 15}, {15, 15}, {15, 40}, {0, 40}}, 0, 12);
    for (int ci : {0, 1, 4}) {
        const Camera3D cam = camera(kCams[ci], {25, 20, 6});
        const Plane pl = Plane::facing(cam);
        auto bodies = interpret3D(inkOfSolid(l, cam, pl, 11), viewOptions(pl));
        CHECK_EQ(bodies.size(), std::size_t(1));
        if (bodies.size() != 1) {
            std::cerr << "  L block, camera " << kCams[ci].name << ": " << bodies.size() << " bodies" << std::endl;
            continue;
        }
        CHECK(bodies[0].kind == BodyKind::Extrusion);
        const Box3 bb = bodies[0].solid.bounds();
        CHECK_NEAR(bb.max.x - bb.min.x, 50.0, 1.01);
        CHECK_NEAR(bb.max.y - bb.min.y, 40.0, 1.01);
        CHECK_NEAR(bb.max.z - bb.min.z, 12.0, 1.01);
        CHECK_EQ(bodies[0].solid.vertices.size(), std::size_t(12));
    }
    // An upright cylinder: r 15, 40 tall, on the ground at (10, 10).
    for (int ci : {0, 2, 4}) {
        const Camera3D cam = camera(kCams[ci], {10, 10, 20});
        const Plane pl = Plane::facing(cam);
        const Vec3 toViewer = -cam.forward();
        const Vec3 side = normalized(cross(Vec3{0, 0, 1}, toViewer)) * 15.0;
        const Vec3 c0{10, 10, 0}, c1{10, 10, 40};
        int seed = 3;
        std::vector<Stroke> ink;
        Stroke top;
        top.id = 1;
        for (int i = 0; i <= 72; ++i) {
            const double a = 2 * kPi * i / 72;
            StrokePoint p;
            p.pos = inkOf(cam, pl, c1 + Vec3{15 * std::cos(a), 15 * std::sin(a), 0}) + Vec2{0.2 * wobble(seed), 0.2 * wobble(seed)};
            p.timeMs = i * 8.0;
            top.points.push_back(p);
        }
        ink.push_back(top);
        ink.push_back(strokeAlong(inkOf(cam, pl, c1 + side), inkOf(cam, pl, c0 + side), seed, 2));
        ink.push_back(strokeAlong(inkOf(cam, pl, c1 - side), inkOf(cam, pl, c0 - side), seed, 3));
        Stroke bottom;
        bottom.id = 4;
        const Vec3 h = normalized(Vec3{toViewer.x, toViewer.y, 0});
        const double a0 = std::atan2(side.y, side.x);
        for (int i = 0; i <= 36; ++i) {  // the near half of the bottom
            double a = a0 + kPi * i / 36;
            if (std::cos(a) * h.x + std::sin(a) * h.y < 0) a = a0 - kPi * i / 36;
            StrokePoint p;
            p.pos = inkOf(cam, pl, c0 + Vec3{15 * std::cos(a), 15 * std::sin(a), 0});
            p.timeMs = i * 8.0;
            bottom.points.push_back(p);
        }
        ink.push_back(bottom);
        auto bodies = interpret3D(ink, viewOptions(pl));
        CHECK_EQ(bodies.size(), std::size_t(1));
        if (bodies.size() != 1) continue;
        const Solid& s = bodies[0].solid;
        CHECK(bodies[0].kind == BodyKind::Cylinder);
        CHECK_NEAR(std::fabs(s.axis.z), 1.0, 1e-9);
        CHECK_NEAR(s.radius, 15.0, 1.01);
        CHECK_NEAR(s.height, 40.0, 1.51);
        Body3D b = bodies[0];
        CHECK(restBody(b, *viewOptions(pl).view, hitGround));
        const Box3 rb = b.solid.bounds();
        CHECK_NEAR(rb.min.z, 0.0, 1e-6);
        CHECK(lineDistance(Vec3{rb.centre().x, rb.centre().y, 0}, toViewer, c0) < 2.0);
    }
}

TEST(View3D, BodiesBecomeASketchAndAnExtrude) {
    const Camera3D cam = camera(kCams[1], {30, -5, 10});
    const Plane pl = Plane::facing(cam);
    const Solid truth = Solid::box({10, -20, 0}, {50, 10, 20});
    auto bodies = interpret3D(inkOfSolid(truth, cam, pl, 5), viewOptions(pl));
    CHECK_EQ(bodies.size(), std::size_t(1));
    if (bodies.empty()) return;
    Body3D b = bodies[0];
    CHECK(restBody(b, *viewOptions(pl).view, hitGround));
    auto f = featureFromBody(b);
    CHECK(f.has_value());
    if (!f) return;
    CHECK_EQ(f->planeId, kPlaneXY);  // sitting on the ground: sketched on XY
    CHECK(!f->flipped);
    CHECK_NEAR(f->depth, 20.0, 1.01);
    CHECK_EQ(f->geometry.size(), std::size_t(4));
    // Lifted off the ground: a plane of its own, square to Z.
    Body3D up = b;
    for (auto& v : up.solid.vertices) v.z += 10;
    for (auto& v : up.outline) v.z += 10;
    auto g = featureFromBody(up);
    CHECK(g.has_value());
    if (g) {
        CHECK_EQ(g->planeId, PlaneId(0));
        CHECK_NEAR(std::fabs(g->plane.normal.z), 1.0, 1e-9);
        CHECK_NEAR(g->plane.origin.z, 10.0, 1e-6);
        CHECK(!g->flipped);
    }
    // A cylinder: a circle and its height.
    Body3D cyl;
    cyl.kind = BodyKind::Cylinder;
    cyl.solid = Solid::cylinder({5, 5, 40}, {0, 0, -1}, 8, 40);  // drawn top down
    auto c = featureFromBody(cyl);
    CHECK(c.has_value());
    if (c) {
        CHECK_EQ(c->planeId, kPlaneXY);
        CHECK(!c->flipped);
        CHECK_NEAR(c->depth, 40.0, 1e-9);
        CHECK_EQ(c->geometry.size(), std::size_t(1));
        CHECK_NEAR(c->geometry[0].radius, 8.0, 1e-9);
    }
}

TEST(View3D, EdgeOnViewFallsBackAndSaysWhy) {
    Camera3D cam = camera(kCams[0], {30, -5, 10});
    cam.setView(Camera3D::StandardView::Front);
    const Plane pl = Plane::facing(cam);
    const Solid truth = Solid::box({10, -20, 0}, {50, 10, 20});
    std::string note;
    interpret3D(inkOfSolid(truth, cam, pl, 5), viewOptions(pl), false, &note);
    CHECK(note.find("turn the view") != std::string::npos);
}

TEST(View3D, WireframeIsInWorldSpace) {
    const Camera3D cam = camera(kCams[1], {30, -5, 10});
    const Plane pl = Plane::facing(cam);
    const Solid truth = Solid::box({10, -20, 0}, {50, 10, 20});
    auto bodies = interpret3D(inkOfSolid(truth, cam, pl, 5), viewOptions(pl));
    CHECK_EQ(bodies.size(), std::size_t(1));
    if (bodies.empty()) return;
    const Solid solid = bodies[0].solid;
    // Seen from two different views: the same 12 edges in the same places;
    // only which are seen changes.
    const auto a = wireframe(solid, -cam.forward());
    const auto b = wireframe(solid, -camera(kCams[4], {0, 0, 0}).forward());
    CHECK_EQ(a.size(), std::size_t(12));
    CHECK_EQ(b.size(), std::size_t(12));
    int seenA = 0;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        CHECK(distance(a[i].pts[0], b[i].pts[0]) < 1e-12);
        CHECK(distance(a[i].pts[1], b[i].pts[1]) < 1e-12);
        seenA += a[i].visible ? 1 : 0;
    }
    CHECK_EQ(seenA, 9);  // a box seen from above and the side: nine edges show
    // A cylinder: its two circles and two outline lines.
    const auto c = wireframe(Solid::cylinder({0, 0, 0}, {0, 0, 1}, 10, 30), Vec3{0.5, -0.5, 0.7});
    int lines = 0;
    for (const auto& e : c) lines += e.pts.size() == 2 ? 1 : 0;
    CHECK_EQ(lines, 2);
}

TEST(View3D, InkLiftedOntoTheBodysEdges) {
    const Solid truth = Solid::box({10, -20, 0}, {50, 10, 20});
    for (int ci : {0, 1, 2, 4}) {
        const Camera3D cam = camera(kCams[ci], {30, -5, 10});
        const Plane pl = Plane::facing(cam);
        const auto ink = inkOfSolid(truth, cam, pl, 13);
        const auto view = *viewOptions(pl).view;
        auto bodies = interpret3D(ink, viewOptions(pl));
        CHECK_EQ(bodies.size(), std::size_t(1));
        if (bodies.empty()) continue;
        Body3D b = bodies[0];
        restBody(b, view, hitGround);
        const auto lifted = liftInk(b, ink, view);
        CHECK_EQ(lifted.size(), ink.size());
        // Every lifted point lies on (close to) an edge of the body, in 3D.
        const auto edges = wireframe(b.solid, view.toViewer);
        double worst = 0;
        for (const auto& pl3 : lifted)
            for (const Vec3& p : pl3) {
                double best = 1e9;
                for (const auto& e : edges) {
                    const Vec3 d = e.pts[1] - e.pts[0];
                    const double t = std::clamp(dot(p - e.pts[0], d) / std::max(dot(d, d), 1e-12), 0.0, 1.0);
                    best = std::min(best, distance(p, e.pts[0] + d * t));
                }
                worst = std::max(worst, best);
            }
        CHECK(worst < 1e-6);  // on an edge exactly (picked by the page, placed along its line of sight)
        // And in front of or behind the flat ink only along the line of sight.
        for (std::size_t s = 0; s < ink.size(); ++s)
            for (std::size_t i = 0; i < ink[s].points.size() && i < lifted[s].size(); ++i) {
                const Vec2 back = pl.worldToSketch(lifted[s][i]);
                CHECK(distance(back, ink[s].points[i].pos) < 1.6);  // moved onto its edge on the page by the wobble at most
            }
    }
}

TEST(View3D, Ink3DRoundTrip) {
    Design d;
    Sketch& s = d.addSketch(kPlaneXY);
    s.content.setGeometry({Primitive::circle({0, 0}, 5)}, {});
    Feature f;
    f.id = 1;
    f.sketch = s.id;
    f.depth = 5;
    d.setFeatures({f});
    Ink3D k;
    k.feature = 1;
    k.sketch = s.id;
    k.strokeIds = {3, 4};
    k.strokes = {{{0, 0, 0}, {1, 2, 3}}, {{4, 5, 6.5}}};
    d.ink3d.push_back(k);
    Ink3D orphan = k;
    orphan.feature = 99;  // its feature is gone: not saved
    d.ink3d.push_back(orphan);
    const Design back = loadDesignFromString(saveDesignToString(d));
    CHECK_EQ(back.ink3d.size(), std::size_t(1));
    if (!back.ink3d.empty()) CHECK(back.ink3d[0] == k);
}

namespace {

int countType(const std::vector<Constraint>& cs, ConstraintType t) {
    int n = 0;
    for (const auto& c : cs) n += c.type == t ? 1 : 0;
    return n;
}

// A box drawn in a turned view, read, rested and made a feature.
std::optional<BodyAsFeature> boxFeature() {
    const Camera3D cam = camera(kCams[1], {30, -5, 10});
    const Plane pl = Plane::facing(cam);
    auto bodies = interpret3D(inkOfSolid(Solid::box({10, -20, 0}, {50, 10, 20}), cam, pl, 5), viewOptions(pl));
    if (bodies.empty()) return std::nullopt;
    Body3D b = bodies[0];
    restBody(b, *viewOptions(pl).view, hitGround);
    return featureFromBody(b);
}

}  // namespace

TEST(View3D, BoxSketchIsClosedJoinedAndConstrained) {
    const auto f = boxFeature();
    CHECK(f.has_value());
    if (!f) return;
    CHECK_EQ(f->geometry.size(), std::size_t(4));
    CHECK_EQ(countType(f->constraints, ConstraintType::Coincident), 4);  // every corner joined
    CHECK_EQ(countType(f->constraints, ConstraintType::Horizontal), 2);
    CHECK_EQ(countType(f->constraints, ConstraintType::Vertical), 2);
    CHECK_EQ(countType(f->constraints, ConstraintType::Distance), 2);    // width and length
    for (const auto& p : f->geometry) CHECK(p.id != 0);
    // As a document: one closed region, and the constraints already hold.
    Document doc;
    doc.setGeometry(f->geometry, f->constraints);
    const auto regions = findRegions(doc);
    CHECK_EQ(regions.size(), std::size_t(1));
    std::vector<Primitive> g = doc.geometry();
    const SolveResult r = solveConstraints(g, doc.constraints());
    CHECK(r.converged);
    CHECK(r.maxError < 1e-6);
    for (std::size_t i = 0; i < g.size(); ++i) {
        CHECK_NEAR(distance(g[i].a, doc.geometry()[i].a), 0.0, 1e-6);
        CHECK_NEAR(distance(g[i].b, doc.geometry()[i].b), 0.0, 1e-6);
    }
}

TEST(View3D, EditingA3DCleanUpExtrudeCanBeKept) {
    const auto bf = boxFeature();
    CHECK(bf.has_value());
    if (!bf) return;
    Document doc;
    doc.setGeometry(bf->geometry, bf->constraints);
    const auto regions = findRegions(doc);
    Feature f;
    f.id = 1;
    f.kind = FeatureKind::Extrude;
    f.depthType = DepthType::Blind;
    f.depth = bf->depth;
    // Made by 3D clean up before this fix: no region points (every outer shape).
    CHECK(featureReady(f, regions));
    f.depth = 35;  // the depth changed in the edit
    CHECK(featureReady(f, regions));
    // The edit shows the shape as chosen, so it can be tapped off and on.
    f.regions = explicitRegions(regions, f.regions);
    CHECK_EQ(f.regions.size(), std::size_t(1));
    CHECK(featureReady(f, regions));
    std::string why;
    Feature none = f;
    none.regions = {{1000, 1000}};  // a point in no shape
    CHECK(!featureReady(none, regions, &why));
    CHECK(!why.empty());
    CHECK(!featureReady(f, {}, &why));
}

TEST(View3D, CylinderSketchIsOneDimensionedCircle) {
    Body3D cyl;
    cyl.kind = BodyKind::Cylinder;
    cyl.solid = Solid::cylinder({5, 5, 0}, {0, 0, 1}, 8, 40);
    const auto c = featureFromBody(cyl);
    CHECK(c.has_value());
    if (!c) return;
    CHECK_EQ(c->geometry.size(), std::size_t(1));
    CHECK(c->geometry[0].kind == PrimitiveKind::Circle);
    CHECK_EQ(countType(c->constraints, ConstraintType::Radius), 1);
    CHECK_EQ(c->constraints.size(), std::size_t(1));
    Document doc;
    doc.setGeometry(c->geometry, c->constraints);
    CHECK_EQ(findRegions(doc).size(), std::size_t(1));
}

TEST(View3D, OlderSketchesAreJoinedOnLoad) {
    // As 3D clean up left them before: four lines, ends meeting, no constraints.
    Design d;
    Sketch& s = d.addSketch(kPlaneXY);
    const Vec2 a{0, 0}, b{30, 0}, c{30, -20}, e{0, -20.0000004};
    s.content.setGeometry({Primitive::line(a, b), Primitive::line(b, c), Primitive::line(c, e), Primitive::line(e, a)}, {});
    Feature f;
    f.id = 1;
    f.sketch = s.id;
    f.depth = 10;
    d.setFeatures({f});
    // A sketch with no feature isn't touched.
    Sketch& other = d.addSketch(kPlaneXY);
    other.content.setGeometry({Primitive::line(a, b), Primitive::line(b, c)}, {});
    Design back = loadDesignFromString(saveDesignToString(d));
    CHECK_EQ(repairFeatureSketches(back), 1);
    const Sketch* rs = back.findSketch(s.id);
    CHECK(rs != nullptr);
    if (!rs) return;
    CHECK_EQ(countType(rs->content.constraints(), ConstraintType::Coincident), 4);
    CHECK_EQ(countType(rs->content.constraints(), ConstraintType::Horizontal), 2);
    CHECK_EQ(countType(rs->content.constraints(), ConstraintType::Vertical), 2);
    CHECK_EQ(findRegions(rs->content).size(), std::size_t(1));
    CHECK(back.findSketch(other.id)->content.constraints().empty());
    CHECK_EQ(repairFeatureSketches(back), 0);  // once is enough
}

namespace {

Body3D boxBody(Vec3 lo, Vec3 hi) {
    // Read with its front face as the outline, going back along +Y, as a
    // drawing in a turned view often is.
    Body3D b;
    b.kind = BodyKind::Box;
    b.fromView = true;
    b.solid = Solid::box(lo, hi);
    b.outline = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}};
    b.extrude = {0, hi.y - lo.y, 0};
    return b;
}

}  // namespace

TEST(View3D, BoxOnTheGroundIsSketchedOnXY) {
    // The view the app's screenshots use, turned about 15 degrees from front.
    Cam c{"turned", 0, 0, false};
    c.yawDeg = -74.8;
    c.pitchDeg = 35.264;
    const Camera3D cam = camera(c, {15, 10, 7});
    const Plane pl = Plane::facing(cam);
    auto bodies = interpret3D(inkOfSolid(Solid::box({0, 0, 0}, {30, 20, 15}), cam, pl, 3), viewOptions(pl));
    CHECK_EQ(bodies.size(), std::size_t(1));
    if (bodies.empty()) return;
    Body3D b = bodies[0];
    restBody(b, *viewOptions(pl).view, hitGround);
    const auto f = featureFromBody(b);
    CHECK(f.has_value());
    if (!f) return;
    CHECK_EQ(f->planeId, kPlaneXY);
    CHECK(!f->flipped);  // up, +Z
    CHECK_NEAR(f->depth, 15.0, 1.01);
    // Read along +Y from its front face: still on the ground.
    const auto g = featureFromBody(boxBody({0, 0, 0}, {30, 20, 15}));
    CHECK(g.has_value());
    if (!g) return;
    CHECK_EQ(g->planeId, kPlaneXY);
    CHECK(!g->flipped);
    CHECK_NEAR(g->depth, 15.0, 1e-9);
    CHECK_EQ(g->geometry.size(), std::size_t(4));
}

TEST(View3D, BoxOnAFaceUsesTheFace) {
    const std::vector<Plane> faces{Plane::make(0, {}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}),   // a side, no
                                   Plane::make(0, {}, {5, 5, 10}, {0, 0, 1}, {1, 0, 0})};  // the top
    const auto f = featureFromBody(boxBody({2, 2, 10}, {22, 12, 25}), 0.01, faces);
    CHECK(f.has_value());
    if (!f) return;
    CHECK_EQ(f->planeId, PlaneId(0));
    CHECK_EQ(f->face, 1);
    CHECK(!f->flipped);
    CHECK_NEAR(f->depth, 15.0, 1e-9);
    CHECK_NEAR(f->plane.normal.z, 1.0, 1e-9);
}

TEST(View3D, FloatingBoxGetsAnOffsetPlane) {
    const auto f = featureFromBody(boxBody({2, 2, 7}, {22, 12, 12}));
    CHECK(f.has_value());
    if (!f) return;
    CHECK_EQ(f->planeId, PlaneId(0));
    CHECK_EQ(f->face, -1);
    CHECK_EQ(f->plane.name, std::string("XY offset 7 mm"));
    CHECK_NEAR(f->plane.normal.z, 1.0, 1e-9);
    CHECK_NEAR(f->plane.origin.z, 7.0, 1e-9);
    CHECK(!f->flipped);
    CHECK_NEAR(f->depth, 5.0, 1e-9);
}

TEST(View3D, BoxesAndOutlinesAgainstTheOtherOriginPlanes) {
    // Off the ground, against the YZ plane: sketched there, going +X.
    const auto x = featureFromBody(boxBody({0, 5, 5}, {10, 15, 15}));
    CHECK(x.has_value());
    if (x) {
        CHECK_EQ(x->planeId, kPlaneYZ);
        CHECK(!x->flipped);
        CHECK_NEAR(x->depth, 10.0, 1e-9);
    }
    // An L outline standing on the XZ plane (y = 0) going back along +Y: XZ's
    // normal is -Y, so the extrude is flipped.
    Body3D l;
    l.kind = BodyKind::Extrusion;
    l.fromView = true;
    l.outline = {{0, 0, 5}, {20, 0, 5}, {20, 0, 10}, {8, 0, 10}, {8, 0, 25}, {0, 0, 25}};
    l.extrude = {0, 12, 0};
    l.solid = Solid::box({0, 0, 5}, {20, 12, 25});  // only its vertices' count matters here
    const auto f = featureFromBody(l);
    CHECK(f.has_value());
    if (f) {
        CHECK_EQ(f->planeId, kPlaneXZ);
        CHECK(f->flipped);
        CHECK_NEAR(f->depth, 12.0, 1e-9);
        CHECK_EQ(f->geometry.size(), std::size_t(6));
        Document doc;
        doc.setGeometry(f->geometry, f->constraints);
        CHECK_EQ(findRegions(doc).size(), std::size_t(1));
    }
    // A wedge (a triangle outline) floating, going along +X: offset from YZ.
    Body3D w;
    w.kind = BodyKind::Extrusion;
    w.fromView = true;
    w.outline = {{4, 0, 3}, {4, 10, 3}, {4, 0, 9}};
    w.extrude = {6, 0, 0};
    const auto g = featureFromBody(w);
    CHECK(g.has_value());
    if (g) {
        CHECK_EQ(g->planeId, PlaneId(0));
        CHECK_EQ(g->plane.name, std::string("YZ offset 4 mm"));
        CHECK(!g->flipped);
    }
}

