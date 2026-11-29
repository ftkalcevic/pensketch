// 3D: maths, the camera, solids, tessellation and drawing, and saving solids.
#include <cmath>

#include "pensketch/camera3d.h"
#include "pensketch/document.h"
#include "pensketch/math3d.h"
#include "pensketch/sketch_io.h"
#include "pensketch/solid.h"
#include "pensketch/undo.h"
#include "testing.h"

using namespace pensketch;

namespace {

bool near3(Vec3 a, Vec3 b, double tol = 1e-9) { return distance(a, b) <= tol; }

struct Recorder : Canvas {
    int fills = 0;
    std::vector<std::vector<Vec2>> lines;
    std::vector<Color> lineColors;
    void fillPolygon(const std::vector<Vec2>&, const Color&) override { ++fills; }
    void strokeCircle(Vec2, double, const Color&, double) override {}
    void strokePolyline(const std::vector<Vec2>& pts, const Color& c, double, bool) override {
        lines.push_back(pts);
        lineColors.push_back(c);
    }
    void fillCircle(Vec2, double, const Color&) override {}
    void drawLabel(Vec2, double, const std::string&, const Color&, const Color&) override {}
};

}  // namespace

TEST(Math3D, VectorsQuaternionsMatrices) {
    CHECK(near3(cross({1, 0, 0}, {0, 1, 0}), {0, 0, 1}));
    CHECK_NEAR(dot(Vec3{1, 2, 3}, Vec3{4, 5, 6}), 32.0, 1e-12);
    CHECK_NEAR(length(normalized(Vec3{3, 4, 12})), 1.0, 1e-12);
    const Vec3 p = anyPerpendicular({0.3, -0.2, 0.9});
    CHECK_NEAR(dot(p, Vec3{0.3, -0.2, 0.9}), 0.0, 1e-12);
    CHECK_NEAR(length(p), 1.0, 1e-12);
    const Quat q = Quat::axisAngle({0, 0, 1}, kPi / 2);
    CHECK(near3(q.rotate({1, 0, 0}), {0, 1, 0}, 1e-12));
    const Quat q2 = Quat::axisAngle({1, 0, 0}, kPi / 2) * q;  // z-turn first, then x-turn
    CHECK(near3(q2.rotate({1, 0, 0}), {0, 0, 1}, 1e-12));
    const Mat4 m = Mat4::translation({10, 20, 30}) * Mat4::rotation(q) * Mat4::scale(2);
    CHECK(near3(m.transformPoint({1, 0, 0}), {10, 22, 30}, 1e-12));
    CHECK(near3(m.inverseAffine().transformPoint({10, 22, 30}), {1, 0, 0}, 1e-12));
    CHECK(near3(m.transformVector({0, 0, 1}), {0, 0, 2}, 1e-12));
    Box3 b;
    CHECK(b.empty());
    b.add({-1, 2, 0});
    b.add({3, 0, 4});
    CHECK(near3(b.centre(), {1, 1, 2}));
}

TEST(Camera3D, ProjectAndBackAgain) {
    for (bool persp : {false, true}) {
        Camera3D cam;
        cam.perspective = persp;
        cam.centre = {400, 300};
        cam.viewportHeight = 600;
        cam.target = {10, 20, 5};
        cam.yaw = 0.7;
        cam.pitch = 0.4;
        cam.distance = 300;
        cam.scale = 2.5;
        if (persp) cam.scale = 0.5 * 600 / std::tan(0.5 * cam.fovDeg * kPi / 180) / cam.distance;
        // The target projects to the middle, at the camera distance.
        const auto t = cam.project(cam.target);
        CHECK_NEAR(t.screen.x, 400, 1e-9);
        CHECK_NEAR(t.screen.y, 300, 1e-9);
        CHECK_NEAR(t.depth, 300, 1e-9);
        // A point projects onto the ray back through its screen position.
        const Vec3 p{40, -15, 22};
        const auto s = cam.project(p);
        const Ray3 r = cam.unproject(s.screen);
        const Vec3 along = r.origin + r.dir * dot(p - r.origin, r.dir);
        CHECK(distance(along, p) < 1e-6);
        // Screen right is the camera's right; up on the screen is world up-ish.
        const auto a = cam.project(cam.target + cam.right() * 10);
        CHECK(a.screen.x > 400);
        const auto u = cam.project(cam.target + Vec3{0, 0, 10});
        CHECK(u.screen.y < 300);
        // Zooming about a point keeps that point where it is on the screen.
        const Vec2 at{520, 210};
        const Vec3 under = cam.pointAtTargetDepth(at);
        cam.zoomAbout(at, 1.7);
        const auto after = cam.project(under);
        CHECK_NEAR(after.screen.x, at.x, 1e-6);
        CHECK_NEAR(after.screen.y, at.y, 1e-6);
    }
}

TEST(Camera3D, OrbitPanFitAndStandardViews) {
    Camera3D cam;
    cam.centre = {400, 300};
    cam.viewportHeight = 600;
    cam.setView(Camera3D::StandardView::Front);
    CHECK(near3(cam.forward(), {0, 1, 0}, 1e-12));  // looking along +y
    CHECK(near3(cam.right(), {1, 0, 0}, 1e-12));
    cam.setView(Camera3D::StandardView::Right);
    CHECK(near3(cam.forward(), {-1, 0, 0}, 1e-12));
    cam.setView(Camera3D::StandardView::Top);
    CHECK(cam.forward().z < -0.999999);
    CHECK(near3(cam.up(), {0, 1, 0}, 1e-5));  // +y up the screen
    cam.setView(Camera3D::StandardView::Iso);
    CHECK_NEAR(cam.forward().x, -1 / std::sqrt(3.0), 1e-12);
    CHECK_NEAR(cam.forward().z, -1 / std::sqrt(3.0), 1e-12);
    // Orbit never flips over the top.
    cam.orbit(0, 100000);
    CHECK(cam.pitch < kPi / 2);
    // Pan: the scene follows the pointer.
    cam.setView(Camera3D::StandardView::Iso);
    const Vec3 p{5, 5, 5};
    const Vec2 before = cam.project(p).screen;
    cam.pan(30, -12);
    const Vec2 after = cam.project(p).screen;
    CHECK_NEAR(after.x - before.x, 30, 1e-6);
    CHECK_NEAR(after.y - before.y, -12, 1e-6);
    // Fit: everything in view, centred.
    Box3 b;
    b.add({0, 0, 0});
    b.add({100, 60, 40});
    cam.fit(b, 800, 600);
    for (double x : {0.0, 100.0})
        for (double y : {0.0, 60.0})
            for (double z : {0.0, 40.0}) {
                const Vec2 s = cam.project({x, y, z}).screen;
                CHECK(s.x > 0 && s.x < 800 && s.y > 0 && s.y < 600);
            }
    CHECK(near3(cam.target, {50, 30, 20}));
}

TEST(Solid, BoxPrismCylinderAndTessellation) {
    const Solid box = Solid::box({0, 0, 0}, {10, 20, 30});
    CHECK_EQ(box.vertices.size(), std::size_t(8));
    CHECK_EQ(box.faces.size(), std::size_t(6));
    const Mesh m = tessellate(box);
    CHECK_EQ(m.facets.size(), std::size_t(6));
    // Every normal points out of the box (away from its centre).
    for (const auto& f : m.facets) {
        Vec3 c{0, 0, 0};
        for (const auto& p : f.pts) c += p;
        c = c / static_cast<double>(f.pts.size());
        CHECK(dot(f.normal, c - Vec3{5, 10, 15}) > 0);
        CHECK_NEAR(length(f.normal), 1.0, 1e-12);
    }
    const Solid prism = Solid::prism({{0, 0}, {30, 0}, {30, 10}, {10, 10}, {10, 25}, {0, 25}}, 0, 8);  // an L
    CHECK_EQ(prism.faces.size(), std::size_t(8));
    const Box3 pb = prism.bounds();
    CHECK(near3(pb.max, {30, 25, 8}));
    const Solid cyl = Solid::cylinder({0, 0, 0}, {0, 0, 2}, 5, 12);
    CHECK(near3(cyl.axis, {0, 0, 1}));
    const Box3 cb = cyl.bounds();
    CHECK(near3(cb.min, {-5, -5, 0}, 1e-9) && near3(cb.max, {5, 5, 12}, 1e-9));
    const Mesh cm = tessellate(cyl, 32);
    CHECK_EQ(cm.facets.size(), std::size_t(34));
    for (int i = 0; i < 32; ++i) {
        const Facet& f = cm.facets[static_cast<std::size_t>(i)];
        Vec3 c{0, 0, 0};
        for (const auto& p : f.pts) c += p;
        c = c / 4.0;
        CHECK(dot(f.normal, Vec3{c.x, c.y, 0}) > 0);  // outward
        CHECK_EQ(f.edge[1], (i + 1) % 32);             // its neighbours, for silhouettes
        CHECK_EQ(f.edge[3], (i + 31) % 32);
    }
    // A cylinder lying along x is bounded right.
    const Box3 lb = Solid::cylinder({0, 0, 0}, {1, 0, 0}, 3, 10).bounds();
    CHECK(near3(lb.min, {0, -3, -3}, 1e-9) && near3(lb.max, {10, 3, 3}, 1e-9));
}

TEST(Solid, DrawingShowsTheVisibleFacesAndEdges) {
    Camera3D cam;
    cam.centre = {400, 300};
    cam.viewportHeight = 600;
    cam.setView(Camera3D::StandardView::Iso);
    Box3 b;
    b.add({0, 0, 0});
    b.add({10, 10, 10});
    cam.fit(b, 800, 600);
    Recorder rc;
    // A box seen from an isometric view: three faces and nine edges.
    const int facets = drawSolids(rc, {Solid::box({0, 0, 0}, {10, 10, 10})}, cam);
    CHECK_EQ(facets, 3);
    const SolidStyle st;
    double edgeLength = 0;
    for (std::size_t i = 0; i < rc.lines.size(); ++i)
        if (rc.lineColors[i] == st.edge) edgeLength += distance(rc.lines[i][0], rc.lines[i][1]);
    // Nine edges, each 10 mm, foreshortened to sqrt(2/3) in isometric; the
    // three between two visible faces are drawn by both (12 in all).
    CHECK_NEAR(edgeLength, 12 * 10 * std::sqrt(2.0 / 3.0) * cam.scale, 1e-6);
    // An upright cylinder: its top circle and the two silhouette lines.
    Recorder rc2;
    drawSolids(rc2, {Solid::cylinder({0, 0, 0}, {0, 0, 1}, 5, 10)}, cam);
    int vertical = 0;
    double verticalLength = 0;
    for (std::size_t i = 0; i < rc2.lines.size(); ++i) {
        if (rc2.lineColors[i] != st.edge) continue;
        const Vec2 d = rc2.lines[i][1] - rc2.lines[i][0];
        if (std::fabs(d.x) < 1e-6 && std::fabs(d.y) > 1e-6) {
            ++vertical;
            verticalLength += std::fabs(d.y);
        }
    }
    // Both silhouettes, the full height each (10 mm upright, foreshortened).
    CHECK_NEAR(verticalLength, 2 * 10 * std::sqrt(2.0 / 3.0) * cam.scale, 1e-6);
    CHECK(vertical >= 2);
}

TEST(Solid, SavedLoadedAndUndone) {
    Document doc;
    UndoStack undo;
    std::vector<Solid> s{Solid::box({0, 0, 0}, {80, 50, 10}), Solid::cylinder({20, 25, 10}, {0, 0, 1}, 12, 20)};
    undo.execute(std::make_unique<SolidsCommand>("Test solid", doc.solids(), s), doc);
    CHECK_EQ(doc.solids().size(), std::size_t(2));
    CHECK(doc.solids()[0].id != 0 || doc.solids()[1].id != 0);
    const Document back = loadFromString(saveToString(doc));
    CHECK_EQ(back.solids().size(), std::size_t(2));
    CHECK(back.solids()[0].kind == SolidKind::Polyhedron && back.solids()[0].faces.size() == 6);
    CHECK(near3(back.solids()[0].vertices[6], {80, 50, 10}));
    CHECK(back.solids()[1].kind == SolidKind::Cylinder);
    CHECK_NEAR(back.solids()[1].radius, 12, 1e-9);
    CHECK(near3(back.solids()[1].base, {20, 25, 10}));
    CHECK(undo.undo(doc));
    CHECK(doc.solids().empty());
    // A file without solids still loads, and doesn't get a "solids" section.
    const std::string plain = saveToString(Document{});
    CHECK(plain.find("solids") == std::string::npos);
    // A bad face is refused.
    const std::string bad =
        "{\"format\":\"pensketch\",\"version\":7,\"strokes\":[],\"solids\":[{\"id\":1,\"type\":\"polyhedron\","
        "\"vertices\":[[0,0,0],[1,0,0],[0,1,0]],\"faces\":[[0,1,5]]}]}";
    bool threw = false;
    try {
        loadFromString(bad);
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}
