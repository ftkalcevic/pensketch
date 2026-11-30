// Milestone 2: closed regions, features, the kernels (simple, and OpenCASCADE
// when built with it), rebuilding, face tags, undo, and file format 9.
#include <cmath>

#include "pensketch/design_history.h"
#include "pensketch/kernel.h"
#include "pensketch/picking.h"
#include "pensketch/profile.h"
#include "pensketch/regenerate.h"
#include "pensketch/sketch_io.h"
#include "testing.h"

using namespace pensketch;

namespace {

Primitive withId(Primitive p, PrimitiveId id) {
    p.id = id;
    return p;
}

// A w x h rectangle at (x, y) (sketch mm) as four lines, ids from `id`.
std::vector<Primitive> rectangle(double x, double y, double w, double h, PrimitiveId id) {
    return {withId(Primitive::line({x, y}, {x + w, y}), id), withId(Primitive::line({x + w, y}, {x + w, y + h}), id + 1),
            withId(Primitive::line({x + w, y + h}, {x, y + h}), id + 2), withId(Primitive::line({x, y + h}, {x, y}), id + 3)};
}

Document docWith(std::vector<Primitive> g) {
    Document d;
    d.setGeometry(std::move(g), {});
    return d;
}

// A design: an 80 x 50 plate sketch on XY (y down, so world y -50..0) with a
// 10 mm circle in it, and an extrude of the plate (the circle a hole) 10 mm.
Design plateDesign(Feature* out = nullptr) {
    Design d;
    Sketch& s = d.addSketch(kPlaneXY);
    auto g = rectangle(0, 0, 80, 50, 1);
    g.push_back(withId(Primitive::circle({40, 25}, 10), 5));
    s.content.setGeometry(g, {});
    Feature f;
    f.id = 1;
    f.name = "Extrude 1";
    f.sketch = s.id;
    f.regions = {{5, 5}};  // the plate, round the circle
    f.depth = 10;
    d.setFeatures({f});
    if (out) *out = f;
    return d;
}

int countTag(const std::vector<KernelFace>& faces, FaceRole role, FeatureId feature) {
    int n = 0;
    for (const auto& f : faces) n += f.tag.role == role && f.tag.feature == feature ? 1 : 0;
    return n;
}

}  // namespace

// ---- Regions ----

TEST(Features, RectangleIsOneLoopAndRegion) {
    const auto regions = findRegions(docWith(rectangle(0, 0, 40, 20, 1)));
    CHECK_EQ(regions.size(), std::size_t(1));
    if (regions.empty()) return;
    CHECK_NEAR(regions[0].area, 800.0, 1e-6);
    CHECK_EQ(regions[0].outer.pieces.size(), std::size_t(4));
    CHECK(regions[0].holes.empty());
    CHECK(insidePolygon(regions[0].outer.polygon, regions[0].inside));
    // The pieces chain end to end.
    const auto& p = regions[0].outer.pieces;
    for (std::size_t i = 0; i < p.size(); ++i) CHECK(distance(p[i].b, p[(i + 1) % p.size()].a) < 1e-9);
}

TEST(Features, NestedLoopsBecomeHoles) {
    auto g = rectangle(0, 0, 100, 60, 1);
    g.push_back(withId(Primitive::circle({30, 30}, 10), 10));
    auto inner = rectangle(60, 20, 20, 20, 20);
    g.insert(g.end(), inner.begin(), inner.end());
    g.push_back(withId(Primitive::circle({70, 30}, 4), 30));  // inside the small square: a hole in it
    const auto regions = findRegions(docWith(g));
    CHECK_EQ(regions.size(), std::size_t(4));
    const int plate = regionAt(regions, {5, 5});
    CHECK(plate >= 0);
    if (plate >= 0) {
        CHECK_EQ(regions[static_cast<std::size_t>(plate)].holes.size(), std::size_t(2));  // the circle and the small square
        CHECK_NEAR(regions[static_cast<std::size_t>(plate)].area, 6000.0 - kPi * 100 - 400, 2.0);
    }
    const int square = regionAt(regions, {62, 22});
    CHECK(square >= 0 && square != plate);
    if (square >= 0) CHECK_EQ(regions[static_cast<std::size_t>(square)].holes.size(), std::size_t(1));
    CHECK(regionAt(regions, {70, 30}) >= 0);   // the small circle is a region too
    CHECK(regionAt(regions, {200, 30}) < 0);
    // Only the outermost by default.
    CHECK_EQ(chosenRegions(regions, {}).size(), std::size_t(1));
}

TEST(Features, ArcsSplinesAndALineAcross) {
    // A slot: two lines and two arcs, drawn in any direction.
    std::vector<Primitive> g{withId(Primitive::line({0, 0}, {40, 0}), 1),
                             withId(Primitive::arcThrough({40, 0}, {50, 10}, {40, 20}), 2),
                             withId(Primitive::line({0, 20}, {40, 20}), 3),  // drawn the other way
                             withId(Primitive::arcThrough({0, 0}, {-10, 10}, {0, 20}), 4)};
    auto regions = findRegions(docWith(g));
    CHECK_EQ(regions.size(), std::size_t(1));
    if (!regions.empty()) CHECK_NEAR(regions[0].area, 800 + kPi * 100, 2.0);
    // A spline closing a U of lines.
    std::vector<Primitive> u{withId(Primitive::line({0, 0}, {0, 30}), 1), withId(Primitive::line({0, 30}, {40, 30}), 2),
                             withId(Primitive::line({40, 30}, {40, 0}), 3),
                             withId(Primitive::spline({{40, 0}, {30, -10}, {10, -10}, {0, 0}}), 4)};
    regions = findRegions(docWith(u));
    CHECK_EQ(regions.size(), std::size_t(1));
    // A line across a rectangle: two regions; construction lines don't count.
    auto r = rectangle(0, 0, 40, 20, 1);
    r.push_back(withId(Primitive::line({20, 0}, {20, 20}), 9));
    Primitive guide = withId(Primitive::line({0, 10}, {40, 10}), 10);
    guide.construction = true;
    r.push_back(guide);
    regions = findRegions(docWith(r));
    CHECK_EQ(regions.size(), std::size_t(2));
    // A dangling line on a closed shape is ignored.
    auto d = rectangle(0, 0, 40, 20, 1);
    d.push_back(withId(Primitive::line({40, 20}, {60, 40}), 9));
    CHECK_EQ(findRegions(docWith(d)).size(), std::size_t(1));
    // Open shapes: none.
    std::vector<Primitive> open{Primitive::line({0, 0}, {10, 0}), Primitive::line({10, 0}, {10, 10})};
    CHECK(findRegions(docWith(open)).empty());
}

TEST(Features, TriangulatesPolygonsWithHoles) {
    const std::vector<Vec2> outer{{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    const std::vector<Vec2> hole{{3, 3}, {7, 3}, {7, 7}, {3, 7}};
    const auto tris = triangulate({outer, hole});
    CHECK(tris.size() % 3 == 0);
    std::vector<Vec2> all = outer;
    all.insert(all.end(), hole.begin(), hole.end());
    double area = 0;
    for (std::size_t t = 0; t + 2 < tris.size(); t += 3)
        area += 0.5 * std::fabs(cross(all[tris[t + 1]] - all[tris[t]], all[tris[t + 2]] - all[tris[t]]));
    CHECK_NEAR(area, 100.0 - 16.0, 1e-9);
    // A concave L.
    const auto l = triangulate({{{0, 0}, {20, 0}, {20, 5}, {5, 5}, {5, 20}, {0, 20}}});
    CHECK_EQ(l.size(), std::size_t(12));
}

// ---- The simple kernel ----

TEST(Features, SimpleKernelExtrudesButDoesNotCut) {
    Design d = plateDesign();
    auto k = makeSimpleKernel();
    CHECK(!k->booleans());
    Regeneration r = regenerate(d, *k);
    CHECK_EQ(r.results.size(), std::size_t(1));
    CHECK(r.results[0].ok);
    CHECK_NEAR(r.mesh.volume, (4000.0 - kPi * 100) * 10, 30.0);  // the circle sampled
    CHECK(!r.mesh.empty());
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::StartCap, 1), 1);
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::EndCap, 1), 1);
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::Side, 1), 5);  // four lines and the hole
    const Box3 b = r.mesh.bounds();
    CHECK_NEAR(b.min.z, 0.0, 1e-9);
    CHECK_NEAR(b.max.z, 10.0, 1e-9);
    CHECK_NEAR(b.min.y, -50.0, 1e-9);  // sketch y down is world -Y on XY
    // The top face is planar, facing up, at z = 10.
    for (const auto& f : r.mesh.faces)
        if (f.tag.role == FaceRole::EndCap) {
            CHECK(f.planar);
            CHECK_NEAR(f.plane.normal.z, 1.0, 1e-9);
            CHECK_NEAR(f.plane.origin.z, 10.0, 1e-9);
        }
    // Normals point out: the triangles of the top face face up.
    // A cut is refused, and the rest carries on.
    Feature cut;
    cut.id = 2;
    cut.kind = FeatureKind::Cut;
    cut.sketch = d.sketches().front().id;
    cut.regions = {{40, 25}};
    cut.depthType = DepthType::ThroughAll;
    Feature more = d.features()[0];
    more.id = 3;
    more.depth = 5;
    more.flipped = true;
    d.setFeatures({d.features()[0], cut, more});
    r = regenerate(d, *k);
    CHECK(r.results[0].ok);
    CHECK(!r.results[1].ok);
    CHECK(!r.results[1].message.empty());
    CHECK(r.results[2].ok);
    CHECK_NEAR(r.mesh.bounds().min.z, -5.0, 1e-9);  // flipped: down
}

TEST(Features, MissingSketchOrRegionIsFlagged) {
    Design d = plateDesign();
    Feature f = d.features()[0];
    f.regions = {{500, 500}};
    Feature g = f;
    g.id = 2;
    g.sketch = 999;
    d.setFeatures({f, g});
    auto k = makeSimpleKernel();
    const Regeneration r = regenerate(d, *k);
    CHECK(!r.results[0].ok);
    CHECK(!r.results[1].ok);
    CHECK(r.mesh.empty());
    CHECK(r.resultFor(2) != nullptr);
}

TEST(Features, PreviewReplacesOrAppends) {
    Feature f;
    Design d = plateDesign(&f);
    auto k = makeSimpleKernel();
    f.depth = 20;
    Regeneration r = regenerate(d, *k, &f);
    CHECK_NEAR(r.mesh.bounds().max.z, 20.0, 1e-9);
    CHECK_EQ(r.results.size(), std::size_t(1));
    Feature g = f;
    g.id = d.newFeatureId();
    g.regions = {{40, 25}};  // the circle
    g.depth = 30;
    r = regenerate(d, *k, &g);
    CHECK_EQ(r.results.size(), std::size_t(2));
    CHECK_NEAR(r.mesh.bounds().max.z, 30.0, 1e-9);
    CHECK_EQ(d.features().size(), std::size_t(1));  // the design itself is untouched
}

// ---- The real kernel (OpenCASCADE, when this build has it) ----

TEST(Features, KernelCutsAndJoins) {
    auto k = makeGeometryKernel();
    if (!k->booleans()) {
        std::cerr << "  (built without OpenCASCADE: cut tests skipped)\n";
        return;
    }
    // The plate without its hole, then the hole cut through all.
    Feature plate;
    Design d = plateDesign(&plate);
    plate.regions = {{5, 5}};
    Feature hole;
    hole.id = 2;
    hole.kind = FeatureKind::Cut;
    hole.sketch = d.sketches().front().id;
    hole.regions = {{40, 25}};
    hole.depthType = DepthType::ThroughAll;
    hole.depth = 1;
    // Plate region includes the circle as a hole already; use a plain plate sketch instead.
    Sketch& s2 = d.addSketch(kPlaneXY);
    s2.content.setGeometry(rectangle(0, 0, 80, 50, 1), {});
    plate.sketch = s2.id;
    plate.regions = {};
    d.setFeatures({plate});
    Regeneration r = regenerate(d, *k);
    CHECK(r.results[0].ok);
    CHECK_NEAR(r.mesh.volume, 40000.0, 1e-3);
    CHECK_EQ(r.mesh.faces.size(), std::size_t(6));
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::Side, 1), 4);
    // The cut, from the plate's bottom (the sketch plane), against the normal: flip it to go up through.
    hole.flipped = true;
    d.setFeatures({plate, hole});
    r = regenerate(d, *k);
    CHECK(r.results[1].ok);
    CHECK_NEAR(r.mesh.volume, 40000.0 - kPi * 100 * 10, 1.0);
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::Side, 2), 1);  // the hole's wall
    CHECK_EQ(r.mesh.faces.size(), std::size_t(7));
    // A boss on the top face: a sketch on a plane attached to the plate's end cap.
    FaceTag top{1, FaceRole::EndCap, 0, 0};
    const KernelFace* topFace = nullptr;
    for (const auto& f : r.mesh.faces)
        if (f.tag == top) topFace = &f;
    CHECK(topFace != nullptr);
    if (!topFace) return;
    CHECK(topFace->planar);
    CHECK_NEAR(topFace->plane.origin.z, 10.0, 1e-6);
    Plane onTop = topFace->plane;
    onTop.attached = true;
    onTop.face = top;
    onTop.name = "Top";
    const PlaneId pid = d.addPlane(onTop);
    Sketch& s3 = d.addSketch(pid);
    s3.content.setGeometry({withId(Primitive::circle(d.findPlane(pid)->worldToSketch({20, -15, 10}), 6), 1)}, {});
    Feature boss;
    boss.id = 3;
    boss.sketch = s3.id;
    boss.depth = 15;
    d.setFeatures({plate, hole, boss});
    r = regenerate(d, *k);
    CHECK(r.results[2].ok);
    CHECK_NEAR(r.mesh.volume, 40000.0 - kPi * 1000 + kPi * 36 * 15, 1.0);
    CHECK_NEAR(r.mesh.bounds().max.z, 25.0, 1e-6);
    // The triangles of the top face cover it, less the hole and the boss.
    {
        double area = 0;
        for (std::size_t t = 0; t + 2 < r.mesh.indices.size(); t += 3) {
            const KernelFace& f = r.mesh.faces[static_cast<std::size_t>(r.mesh.triangleFace[t / 3])];
            if (!(f.tag == top)) continue;
            const Vec3 a = r.mesh.positions[r.mesh.indices[t]], b = r.mesh.positions[r.mesh.indices[t + 1]],
                       c = r.mesh.positions[r.mesh.indices[t + 2]];
            area += 0.5 * length(cross(b - a, c - a));
            CHECK(dot(cross(b - a, c - a), Vec3{0, 0, 1}) > 0);  // facing up, out of the part
        }
        CHECK_NEAR(area, 4000.0 - kPi * 100 - kPi * 36, 2.0);
    }
    // Thicker plate: the face tags stay, the top plane follows, the boss rides up.
    plate.depth = 12;
    d.setFeatures({plate, hole, boss});
    r = regenerate(d, *k);
    for (const auto& res : r.results) CHECK(res.ok);
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::EndCap, 1), 1);
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::Side, 1), 4);
    CHECK_EQ(countTag(r.mesh.faces, FaceRole::Side, 2), 1);
    CHECK_EQ(r.movedPlanes.size(), std::size_t(1));
    if (!r.movedPlanes.empty()) CHECK_NEAR(r.movedPlanes[0].origin.z, 12.0, 1e-6);
    CHECK_NEAR(r.mesh.bounds().max.z, 27.0, 1e-6);
    // Picking the top face finds its tag.
    Camera3D cam;
    cam.centre = {400, 300};
    cam.viewportHeight = 600;
    cam.setView(Camera3D::StandardView::Top);
    PickOptions o;
    o.part = &r.mesh;
    o.sketches = false;
    const Pick p = pickAt(d, cam, cam.project({70, -40, 12}).screen, o);
    CHECK(p.kind == Pick::Kind::BodyFace);
    CHECK(p.tag == top);
    // Symmetric extrude.
    Feature sym = plate;
    sym.depthType = DepthType::Symmetric;
    sym.depth = 8;
    d.setFeatures({sym});
    r = regenerate(d, *k);
    CHECK_NEAR(r.mesh.bounds().min.z, -4.0, 1e-6);
    CHECK_NEAR(r.mesh.bounds().max.z, 4.0, 1e-6);
}

// ---- Undo and files ----

TEST(Features, DesignHistoryUndoesAndRedoes) {
    Feature f;
    Design d = plateDesign(&f);
    DesignHistory h;
    CHECK(h.isClean());
    const DesignSnapshot before = snapshotOf(d);
    Feature g = f;
    g.depth = 25;
    d.setFeatures({g});
    h.record("Edit Extrude 1", before, snapshotOf(d));
    CHECK(!h.isClean());
    CHECK(h.undo(d));
    CHECK_NEAR(d.features()[0].depth, 10.0, 0);
    CHECK(h.isClean());
    CHECK(h.redo(d));
    CHECK_NEAR(d.features()[0].depth, 25.0, 0);
    CHECK(!h.canRedo());
    h.record("Nothing", snapshotOf(d), snapshotOf(d));  // no change: not recorded
    CHECK_EQ(h.undoName(), std::string("Edit Extrude 1"));
}

TEST(Features, Version9RoundTripAndVersion8) {
    Feature f;
    Design d = plateDesign(&f);
    Feature c;
    c.id = 2;
    c.kind = FeatureKind::Cut;
    c.name = "Cut 1";
    c.sketch = f.sketch;
    c.regions = {{40, 25}};
    c.depthType = DepthType::ThroughAll;
    c.flipped = true;
    d.setFeatures({f, c});
    Plane p = Plane::make(0, "Top", {0, 0, 10}, {0, 0, 1}, {1, 0, 0});
    p.attached = true;
    p.face = {1, FaceRole::EndCap, 0, 0};
    const PlaneId pid = d.addPlane(p);
    const std::string text = saveDesignToString(d);
    CHECK(text.find("\"version\": " + std::to_string(kSketchFormatVersion)) != std::string::npos);
    const Design back = loadDesignFromString(text);
    CHECK(back.features() == d.features());
    const Plane* bp = back.findPlane(pid);
    CHECK(bp != nullptr);
    if (bp) {
        CHECK(bp->attached);
        CHECK(bp->face == p.face);
    }
    CHECK_EQ(saveDesignToString(back), text);
    // A version 8 file (no features) still loads.
    const Design v8 = loadDesignFromString(
        R"({"format":"pensketch","version":8,"sketches":[{"id":1,"name":"S","plane":1,
            "content":{"format":"pensketch","version":7,"strokes":[]}}],"features":[]})");
    CHECK(v8.features().empty());
    CHECK_EQ(v8.sketches().size(), std::size_t(1));
    // Bad features are refused.
    CHECK_THROWS(loadDesignFromString(R"({"format":"pensketch","version":9,"sketches":[],
        "features":[{"id":1,"type":"extrude","sketch":5,"depth":3}]})"), SketchFormatError);
    CHECK_THROWS(loadDesignFromString(R"({"format":"pensketch","version":9,"sketches":[{"id":1,"plane":1,
        "content":{"format":"pensketch","version":7,"strokes":[]}}],
        "features":[{"id":1,"type":"revolve","sketch":1,"depth":3}]})"), SketchFormatError);
}
