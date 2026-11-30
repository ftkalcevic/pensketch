// The 3D-first workspace (core): planes and their transforms, ray-plane,
// the design, picking, drawing a sketch on its plane, the model tree, camera
// blending, and the version 8 file with the version 7 migration.
#include <cmath>

#include "pensketch/design.h"
#include "pensketch/kernel.h"
#include "pensketch/model_tree.h"
#include "pensketch/picking.h"
#include "pensketch/plane.h"
#include "pensketch/plane_canvas.h"
#include "pensketch/scene_renderer.h"
#include "pensketch/sketch_io.h"
#include "testing.h"

using namespace pensketch;

namespace {

bool near3(Vec3 a, Vec3 b, double tol = 1e-9) { return distance(a, b) <= tol; }
bool near2(Vec2 a, Vec2 b, double tol = 1e-9) { return distance(a, b) <= tol; }

Camera3D viewCamera() {
    Camera3D c;
    c.centre = {400, 300};
    c.viewportHeight = 600;
    c.scale = 2.0;
    c.syncScaleAndDistance(true);
    return c;
}

struct Recorder : Canvas {
    std::vector<std::vector<Vec2>> lines;
    std::vector<Color> lineColors;
    std::vector<Vec2> dots;
    std::vector<Rect> textBoxes;
    void fillPolygon(const std::vector<Vec2>&, const Color&) override {}
    void strokeCircle(Vec2 c, double, const Color&, double) override { dots.push_back(c); }
    void strokePolyline(const std::vector<Vec2>& pts, const Color& c, double, bool) override {
        lines.push_back(pts);
        lineColors.push_back(c);
    }
    void fillCircle(Vec2 c, double, const Color&) override { dots.push_back(c); }
    void drawLabel(Vec2 c, double, const std::string&, const Color&, const Color&) override { dots.push_back(c); }
    void drawTextLeft(const Rect& box, const std::string&, double, const Color&, const std::string&, bool,
                      bool) override {
        textBoxes.push_back(box);
    }
};

Sketch& lineSketch(Design& d, PlaneId plane) {
    Sketch& s = d.addSketch(plane);
    Primitive l = Primitive::line({0, 0}, {40, 0});
    s.content.setGeometry({l}, {});
    return s;
}

}  // namespace

// ---- Planes ----

TEST(Workspace, OriginPlanesHaveStableIdsAndRightHandedFrames) {
    const auto planes = originPlanes();
    CHECK_EQ(planes.size(), std::size_t(3));
    CHECK_EQ(planes[0].id, kPlaneXY);
    CHECK_EQ(planes[1].id, kPlaneXZ);
    CHECK_EQ(planes[2].id, kPlaneYZ);
    CHECK(near3(planes[0].yAxis(), {0, 1, 0}));   // XY: Y up, seen from the top
    CHECK(near3(planes[1].yAxis(), {0, 0, 1}));   // XZ: Z up, seen from the front
    CHECK(near3(planes[2].yAxis(), {0, 0, 1}));   // YZ: Z up, seen from the right
    for (const auto& p : planes) {
        CHECK(p.isOrigin());
        CHECK_NEAR(dot(p.normal, p.xAxis), 0.0, 1e-12);
        CHECK(near3(cross(p.xAxis, p.yAxis()), p.normal));
    }
}

TEST(Workspace, PlaneAndSketchTransformsRoundTrip) {
    const Plane p = Plane::make(7, "tilted", {10, -5, 3}, {1, 1, 1}, {1, 0, 0});
    CHECK_NEAR(length(p.normal), 1.0, 1e-12);
    CHECK_NEAR(dot(p.normal, p.xAxis), 0.0, 1e-12);
    const Vec2 q{12.5, -7.25};
    CHECK(near2(p.fromWorld(p.toWorld(q)), q, 1e-9));
    CHECK(near2(p.worldToSketch(p.sketchToWorld(q)), q, 1e-9));
    // Sketch y runs down: the same point as plane mm with y flipped.
    CHECK(near3(p.sketchToWorld({3, 4}), p.toWorld({3, -4})));
    // A point off the plane drops square onto it.
    CHECK(near2(p.fromWorld(p.toWorld(q) + p.normal * 9.0), q, 1e-9));
    CHECK_NEAR(p.signedDistance(p.toWorld(q) + p.normal * 9.0), 9.0, 1e-9);
    // On XY a page drawing keeps its look from the top: page y down is world -Y.
    const Plane xy = originPlanes()[0];
    CHECK(near3(xy.sketchToWorld({20, 30}), {20, -30, 0}));
}

TEST(Workspace, RayPlaneIntersection) {
    const Plane xy = originPlanes()[0];
    Ray3 down{{5, 6, 10}, {0, 0, -1}};
    auto t = xy.intersect(down);
    CHECK(t.has_value());
    CHECK_NEAR(*t, 10.0, 1e-12);
    Ray3 up{{5, 6, 10}, {0, 0, 1}};
    CHECK(!xy.intersect(up).has_value());       // the plane is behind
    Ray3 along{{5, 6, 10}, {1, 0, 0}};
    CHECK(!xy.intersect(along).has_value());    // parallel
    // The finite display square.
    CHECK(rayPlaneSquare(down, xy, 50).has_value());
    Ray3 outside{{80, 6, 10}, {0, 0, -1}};
    CHECK(!rayPlaneSquare(outside, xy, 50).has_value());
}

TEST(Workspace, ScreenToSketchAndBackThroughTheCamera) {
    for (bool persp : {false, true}) {
        Camera3D cam = viewCamera();
        cam.perspective = persp;
        cam.setView(Camera3D::StandardView::Iso);
        const Plane xz = originPlanes()[1];
        for (Vec2 q : {Vec2{0, 0}, Vec2{25, -10}, Vec2{-40, 33}}) {
            const Vec2 s = sketchToScreen(cam, xz, q);
            const auto back = screenToSketch(cam, xz, s);
            CHECK(back.has_value());
            if (back) CHECK(near2(*back, q, 1e-6));
        }
    }
}

TEST(Workspace, LookingAtAPlanePutsXRightAndYUp) {
    for (const Plane& p : originPlanes()) {
        const Camera3D c = lookingAt(viewCamera(), p, p.origin);
        CHECK(facesPlane(c, p));
        CHECK(near3(c.right(), p.xAxis, 1e-5));
        CHECK(near3(c.up(), p.yAxis(), 1e-5));
        // Sketch mm then map to the screen like the 2D page: x right, y down.
        const ViewTransform v = sketchView(c, p, 96.0);
        for (Vec2 q : {Vec2{0, 0}, Vec2{10, 0}, Vec2{0, 10}, Vec2{-7, 3}})
            CHECK(near2(v.toScreen(q), sketchToScreen(c, p, q), 1e-3));
    }
    // A face pointing down (seen from below) still gets X to the right.
    const Plane under = Plane::make(9, "under", {0, 0, -5}, {0, 0, -1}, {1, 0, 0});
    const Camera3D c = lookingAt(viewCamera(), under, under.origin);
    CHECK(facesPlane(c, under));
    // The screen plane the free ink goes on.
    Camera3D iso = viewCamera();
    const Plane screen = Plane::facing(iso);
    CHECK(facesPlane(iso, screen));
}

TEST(Workspace, CameraBlendTakesTheShortWayRound) {
    Camera3D a = viewCamera(), b = viewCamera();
    a.yaw = kPi - 0.1;
    b.yaw = -kPi + 0.1;
    a.scale = 1;
    b.scale = 4;
    b.target = {10, 0, 0};
    const Camera3D mid = blendCameras(a, b, 0.5);
    CHECK_NEAR(std::fabs(std::remainder(mid.yaw - kPi, 2 * kPi)), 0.0, 1e-9);  // through 180, not 0
    CHECK_NEAR(mid.scale, 2.0, 1e-9);                                           // geometric
    CHECK(near3(mid.target, {5, 0, 0}));
    CHECK_NEAR(blendCameras(a, b, 1.0).yaw, b.yaw, 0);
    CHECK_NEAR(easeInOut(0), 0.0, 0);
    CHECK_NEAR(easeInOut(1), 1.0, 0);
    CHECK_NEAR(easeInOut(0.5), 0.5, 1e-12);
}

// ---- The design ----

TEST(Workspace, DesignHoldsPlanesSketchesAndSolids) {
    Design d;
    CHECK_EQ(d.planes().size(), std::size_t(3));
    CHECK(d.sketches().empty());
    const PlaneId pid = d.addPlane(Plane::make(0, "", {0, 0, 10}, {0, 0, 1}, {1, 0, 0}));
    CHECK(pid >= kFirstUserPlane);
    CHECK(d.findPlane(pid) != nullptr);
    Sketch& s1 = d.addSketch(kPlaneXZ);
    Sketch& f1 = d.addSketch(pid, {}, true);
    CHECK_EQ(s1.name, std::string("Sketch 1"));
    CHECK_EQ(f1.name, std::string("Free ink 1"));
    CHECK(&d.planeOf(s1) == d.findPlane(kPlaneXZ));
    // References stay good as sketches are added.
    Document* content = &s1.content;
    for (int i = 0; i < 20; ++i) d.addSketch(kPlaneXY);
    CHECK(content == &d.findSketch(s1.id)->content);
    // Solids: the design's own and each sketch's.
    d.designContent().setSolids({Solid::box({0, 0, 0}, {10, 10, 10})});
    s1.content.setSolids({Solid::cylinder({0, 0, 0}, {0, 0, 1}, 5, 10)});
    CHECK_EQ(d.allSolids().size(), std::size_t(2));
    const auto before = d.contentRevision();
    s1.content.setSolids({});
    CHECK(d.contentRevision() != before);
    CHECK(d.removeSketch(f1.id));
    CHECK(d.findSketch(f1.id) == nullptr);
    CHECK(d.planeDisplayHalfSize() >= 50.0);
}

TEST(Workspace, SketchGeometryInWorldSpace) {
    Design d;
    Sketch& s = lineSketch(d, kPlaneXZ);
    Stroke ink;
    ink.points = {StrokePoint{{0, 10}}, StrokePoint{{5, 10}}};
    s.content.add(ink);
    const auto w = sketchGeometryInWorld(s, d.planeOf(s));
    CHECK_EQ(w.size(), std::size_t(2));
    CHECK(near3(w[0].points.front(), {0, 0, 0}));
    CHECK(near3(w[0].points.back(), {40, 0, 0}));  // XZ: sketch x is world X
    CHECK(!w[0].ink);
    CHECK(w[1].ink);
    CHECK(near3(w[1].points.front(), {0, 0, -10}));  // sketch y down is world -Z
    CHECK_EQ(sketchGeometryInWorld(s, d.planeOf(s), 2.0, false).size(), std::size_t(1));
    const Box3 b = d.bounds();
    CHECK(!b.empty());
    CHECK_NEAR(b.max.x, 40.0, 1e-9);
}

// ---- Picking ----

TEST(Workspace, PickingPlanesFacesAndSketches) {
    Design d;
    Camera3D cam = viewCamera();
    cam.setView(Camera3D::StandardView::Top);
    // Straight down on the XY plane, away from the other two (seen edge on).
    Pick p = pickAt(d, cam, cam.project({20, 20, 0}).screen);
    CHECK(p.kind == Pick::Kind::Plane);
    CHECK_EQ(p.plane, kPlaneXY);
    // Outside the display square: nothing.
    const double far = d.planeDisplayHalfSize() * 1.5;
    CHECK(pickAt(d, cam, cam.project({far, far, 0}).screen).kind == Pick::Kind::None);

    // A box on the plane: its top face wins over the plane below.
    Solid box = Solid::box({0, 0, 0}, {30, 30, 10});
    box.id = 5;
    d.designContent().setSolids({box});
    p = pickAt(d, cam, cam.project({15, 15, 10}).screen);
    CHECK(p.kind == Pick::Kind::Face);
    CHECK_EQ(p.solid, SolidId(5));
    const auto fp = facePlane(box, p.face);
    CHECK(fp.has_value());
    if (fp) {
        CHECK(near3(fp->normal, {0, 0, 1}, 1e-9));
        CHECK_NEAR(fp->origin.z, 10.0, 1e-9);
        CHECK(near3(fp->xAxis, {1, 0, 0}, 1e-9));
    }
    CHECK_NEAR(p.point.z, 10.0, 1e-6);

    // Sketch geometry near the pointer wins over a face it lies on, but not
    // when the face hides it (a sketch under the box).
    Sketch& s = d.addSketch(kPlaneXY);
    s.content.setGeometry({Primitive::line({0, -15}, {30, -15})}, {});  // world y = 15, z = 0: under the top
    const Vec2 onLine = cam.project({15, 15, 0}).screen + Vec2{0, 3};
    CHECK(pickAt(d, cam, onLine).kind == Pick::Kind::Face);
    Plane top = Plane::make(0, "top", {0, 0, 10}, {0, 0, 1}, {1, 0, 0});
    Sketch& onTop = d.addSketch(d.addPlane(top));
    onTop.content.setGeometry({Primitive::line({0, -20}, {30, -20})}, {});  // world y = 20, z = 10
    const Vec2 onTopLine = cam.project({15, 20, 10}).screen + Vec2{0, 3};
    p = pickAt(d, cam, onTopLine);
    CHECK(p.kind == Pick::Kind::Sketch);
    CHECK_EQ(p.sketch, onTop.id);
    PickOptions noSketch;
    noSketch.skipSketch = onTop.id;
    CHECK(pickAt(d, cam, onTopLine, noSketch).kind == Pick::Kind::Face);
    // Beside the box the sketch on the ground is in plain view.
    s.content.setGeometry({Primitive::line({40, -5}, {60, -5})}, {});
    p = pickAt(d, cam, cam.project({50, 5, 0}).screen + Vec2{0, 3});
    CHECK(p.kind == Pick::Kind::Sketch);
    CHECK_EQ(p.sketch, s.id);
}

TEST(Workspace, PickingCylinderEndsButNotItsSide) {
    Solid c = Solid::cylinder({0, 0, 0}, {0, 0, 1}, 10, 20);
    c.id = 3;
    Ray3 down{{2, 1, 100}, {0, 0, -1}};
    auto h = raySolid(down, c);
    CHECK(h.has_value());
    if (h) {
        CHECK_EQ(h->face, 1);  // the far (top) end
        CHECK_NEAR(h->t, 80.0, 1e-9);
    }
    Ray3 side{{100, 0, 5}, {-1, 0, 0}};
    h = raySolid(side, c);
    CHECK(h.has_value());
    if (h) {
        CHECK_EQ(h->face, 2);
        CHECK_NEAR(h->point.x, 10.0, 1e-9);
    }
    CHECK(facePlane(c, 1).has_value());
    CHECK(!facePlane(c, 2).has_value());
    CHECK_EQ(faceOutline(c, 0, 16).size(), std::size_t(16));
    // In the design: a side hit picks nothing (and hides the plane behind).
    Design d;
    d.designContent().setSolids({c});
    Camera3D cam = viewCamera();
    cam.setView(Camera3D::StandardView::Front);
    CHECK(pickAt(d, cam, cam.project({0, -10, 10}).screen).kind == Pick::Kind::None);
}

// ---- Drawing a sketch on its plane ----

TEST(Workspace, PlaneCanvasIsTheScreenWhenLookingStraightAtThePlane) {
    const Plane xy = originPlanes()[0];
    const Camera3D cam = lookingAt(viewCamera(), xy, {5, -5, 0});
    const ViewTransform v = sketchView(cam, xy, 96.0);
    Recorder rec;
    PlaneCanvas pc(rec, cam, xy, v);
    const std::vector<Vec2> flat{v.toScreen({0, 0}), v.toScreen({20, 10})};
    pc.strokePolyline(flat, Color{}, 1.0, false);
    CHECK_EQ(rec.lines.size(), std::size_t(1));
    CHECK(near2(rec.lines[0][0], flat[0], 1e-6));
    CHECK(near2(rec.lines[0][1], flat[1], 1e-6));
}

TEST(Workspace, PlaneCanvasFollowsThePlaneWhenOrbited) {
    Design d;
    Sketch& s = lineSketch(d, kPlaneXZ);
    const Plane& pl = d.planeOf(s);
    Camera3D cam = viewCamera();
    cam.setView(Camera3D::StandardView::Iso);
    const ViewTransform v = sketchView(cam, pl, 96.0);
    Recorder rec;
    PlaneCanvas pc(rec, cam, pl, v);
    pc.setFade(1.0f, Color{1, 1, 1, 1});
    SceneRenderer r;
    r.mode = DisplayMode::Geometry;
    r.drawGeometry(pc, s.content, v);
    CHECK(!rec.lines.empty());
    // The line's ends land where the camera puts (0,0,0) and (40,0,0).
    bool found = false;
    for (const auto& l : rec.lines)
        if (l.size() == 2 && near2(l[0], cam.project({0, 0, 0}).screen, 1e-6) &&
            near2(l[1], cam.project({40, 0, 0}).screen, 1e-6))
            found = true;
    CHECK(found);
    // Faded all the way: the colours are the fade colour.
    for (const auto& c : rec.lineColors) CHECK(c.r == 1.f && c.g == 1.f && c.b == 1.f);
}

// ---- Model tree ----

TEST(Workspace, ModelTreeListsPlanesAndSketchesAndCollapses) {
    Design d;
    d.addSketch(kPlaneXY);
    d.addSketch(kPlaneYZ, "Bearing seat");
    ModelTree t;
    t.setItems(ModelTree::itemsFor(d));
    CHECK_EQ(t.items().size(), std::size_t(7));  // 2 sections, 3 planes, 2 sketches
    CHECK(t.items()[1].kind == TreeItem::Kind::Plane);
    CHECK_EQ(t.items()[6].label, std::string("Bearing seat (YZ)"));
    t.layout({0, 100}, 200, 40, 1000);
    CHECK_EQ(t.hitTest({10, 110}), ModelTree::kHeader);
    CHECK_EQ(t.hitTest({10, 150}), 0);   // the first row: a section
    CHECK_EQ(t.hitTest({10, 190}), 1);   // XY plane
    CHECK_EQ(t.hitTest({10, 390}), 6);   // the last sketch
    CHECK_EQ(t.hitTest({10, 430}), ModelTree::kNone);
    CHECK(t.hover({10, 190}));
    CHECK(!t.hover({12, 195}));
    t.toggle();
    CHECK(t.collapsed());
    CHECK_EQ(t.hitTest({10, 190}), ModelTree::kNone);
    CHECK_NEAR(t.bounds().height(), 40.0, 1e-9);  // just the header
    // A short window shows the rows that fit.
    t.toggle();
    t.layout({0, 100}, 200, 40, 300);
    CHECK_EQ(t.hitTest({10, 270}), 3);
    CHECK_EQ(t.hitTest({10, 310}), ModelTree::kNone);
    Recorder rec;
    t.draw(rec, TreeItem::Kind::Plane, kPlaneXY, 0);
    CHECK(!rec.textBoxes.empty());
}

// ---- Files ----

TEST(Workspace, Version8RoundTrip) {
    Design d;
    const PlaneId face = d.addPlane(Plane::make(0, "Top of box", {15, 15, 10}, {0, 0, 1}, {1, 0, 0}));
    Sketch& s = lineSketch(d, kPlaneXZ);
    Stroke ink;
    ink.points = {StrokePoint{{1, 2}}, StrokePoint{{3, 4}}};
    s.content.add(ink);
    Sketch& f = d.addSketch(face, "On the box");
    f.freeInk = true;
    d.designContent().setSolids({Solid::box({0, 0, 0}, {30, 30, 10})});
    s.content.setSolids({Solid::cylinder({0, 0, 0}, {0, 0, 1}, 5, 10)});
    d.camera.yaw = 0.3;
    d.camera.pitch = 0.4;
    d.camera.scale = 2.5;
    d.camera.perspective = true;
    d.camera.target = {1, 2, 3};
    d.activeSketch = s.id;

    const std::string text = saveDesignToString(d);
    const Design back = loadDesignFromString(text);
    CHECK_EQ(back.planes().size(), std::size_t(4));
    const Plane* bp = back.findPlane(face);
    CHECK(bp != nullptr);
    if (bp) {
        CHECK_EQ(bp->name, std::string("Top of box"));
        CHECK(near3(bp->origin, {15, 15, 10}, 1e-6));
    }
    CHECK_EQ(back.sketches().size(), std::size_t(2));
    const Sketch& bs = back.sketches().front();
    CHECK_EQ(bs.id, s.id);
    CHECK_EQ(bs.plane, kPlaneXZ);
    CHECK_EQ(bs.name, std::string("Sketch 1"));
    CHECK_EQ(bs.content.size(), std::size_t(1));
    CHECK_EQ(bs.content.geometry().size(), std::size_t(1));
    CHECK_EQ(bs.content.solids().size(), std::size_t(1));
    CHECK(back.sketches().back().freeInk);
    CHECK_EQ(back.sketches().back().plane, face);
    CHECK_EQ(back.designContent().solids().size(), std::size_t(1));
    CHECK_NEAR(back.camera.yaw, 0.3, 1e-6);
    CHECK_NEAR(back.camera.pitch, 0.4, 1e-6);
    CHECK_NEAR(back.camera.scale, 2.5, 1e-6);
    CHECK(back.camera.perspective);
    CHECK(near3(back.camera.target, {1, 2, 3}, 1e-6));
    CHECK_EQ(back.activeSketch, s.id);
    // And the same again: stable.
    CHECK_EQ(saveDesignToString(back), text);
    const json::Value v = json::parse(text);
    CHECK_NEAR(v.find("version")->asNumber(), kSketchFormatVersion, 0);
    CHECK(v.find("features")->isArray());
}

TEST(Workspace, Version7FileLoadsAsOneSketchOnXY) {
    Document old;
    Stroke ink;
    ink.points = {StrokePoint{{10, 20}}, StrokePoint{{30, 20}}};
    old.add(ink);
    old.setGeometry({Primitive::line({10, 20}, {30, 20})}, {});
    Solid box = Solid::box({0, 0, 0}, {5, 5, 5});
    old.setSolids({box});
    const std::string v7 = saveToString(old);
    CHECK(v7.find("\"version\": 7") != std::string::npos);
    const Design d = loadDesignFromString(v7);
    CHECK_EQ(d.sketches().size(), std::size_t(1));
    const Sketch& s = d.sketches().front();
    CHECK_EQ(s.plane, kPlaneXY);
    CHECK_EQ(s.name, std::string("Sketch 1"));
    CHECK_EQ(s.content.size(), std::size_t(1));
    CHECK_EQ(s.content.geometry().size(), std::size_t(1));
    CHECK_EQ(s.content.solids().size(), std::size_t(1));  // kept, with the strokes they came from
    CHECK_EQ(d.allSolids().size(), std::size_t(1));
    // Seen from the top, it looks as it did on the page.
    const auto w = sketchGeometryInWorld(s, d.planeOf(s));
    CHECK(near3(w[0].points.front(), {10, -20, 0}));
    // Saved again it is a version 8 file.
    CHECK(saveDesignToString(d).find("\"version\": " + std::to_string(kSketchFormatVersion)) != std::string::npos);
}

TEST(Workspace, OlderFilesAndBadVersion8Files) {
    const std::string sample = std::string(PENSKETCH_TEST_DATA) + "/frank_3d_samples.json";  // version 6
    const Design d = loadDesignFromFile(sample);
    CHECK_EQ(d.sketches().size(), std::size_t(1));
    CHECK(d.sketches().front().content.size() > 20);
    CHECK(loadDesignFromString(R"({"format":"pensketch","version":1,"strokes":[]})").sketches().size() == 1);
    CHECK_THROWS(loadDesignFromString(R"({"format":"pensketch","version":99,"sketches":[]})"), SketchFormatError);
    CHECK_THROWS(loadDesignFromString(R"({"format":"pensketch","version":8})"), SketchFormatError);
    CHECK_THROWS(loadDesignFromString(R"({"format":"pensketch","version":8,"sketches":[{"id":1,"plane":42,
        "content":{"format":"pensketch","version":7,"strokes":[]}}]})"), SketchFormatError);
    // A one-sketch reader refuses a whole design rather than misreading it.
    CHECK_THROWS(loadFromString(R"({"format":"pensketch","version":8,"sketches":[]})"), SketchFormatError);
    const Design empty = loadDesignFromString(R"({"format":"pensketch","version":8,"sketches":[]})");
    CHECK_EQ(empty.planes().size(), std::size_t(3));
}

TEST(Workspace, GeometryKernelIsOptional) {
    // Built with or without OpenCASCADE; with it, it names itself.
    const auto k = makeGeometryKernel();
    CHECK(k != nullptr);  // OpenCASCADE, or the simple kernel without it
    if (k) CHECK(k->booleans() == (k->name().find("OpenCASCADE") != std::string::npos));
}
