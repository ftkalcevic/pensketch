#include "pensketch/scene_renderer.h"
#include "testing.h"

using namespace pensketch;

namespace {
// Records what the renderer asked to draw.
struct RecordingCanvas : Canvas {
    std::vector<std::vector<Vec2>> polygons;
    std::vector<Color> colors;
    int circles = 0;
    Vec2 lastCircleCentre;
    double lastCircleRadius = 0;

    void fillPolygon(const std::vector<Vec2>& pts, const Color& c) override {
        polygons.push_back(pts);
        colors.push_back(c);
    }
    void strokeCircle(Vec2 c, double r, const Color&, double) override {
        ++circles;
        lastCircleCentre = c;
        lastCircleRadius = r;
    }
};

Stroke line(Vec2 a, Vec2 b) {
    Stroke s;
    s.style.widthMm = 1.0;
    s.points = {{a, 0, 1.0}, {b, 5, 1.0}};
    return s;
}
}  // namespace

TEST(SceneRenderer, StrokeDrawnInScreenPixels) {
    RecordingCanvas c;
    SceneRenderer r;
    r.curve = PressureCurve{1.0, 1.0};
    ViewTransform v(96);
    v.setZoom(2.0);
    v.setPan({100, 50});
    const Stroke s = line({0, 0}, {10, 0});
    r.drawStroke(c, s, v);
    CHECK_EQ(c.polygons.size(), std::size_t(1));
    // All points within half the width (in pixels) of the transformed centre line.
    const Vec2 a = v.toScreen({0, 0}), b = v.toScreen({10, 0});
    const double half = v.lengthToScreen(0.5);
    for (const auto& p : c.polygons[0]) CHECK(distancePointSegment(p, a, b) <= half + 1e-6);
    CHECK(c.colors[0] == s.style.color);
}

TEST(SceneRenderer, DocumentSkipsOffscreenStrokes) {
    RecordingCanvas c;
    SceneRenderer r;
    ViewTransform v(96);
    Document d;
    d.add(line({1, 1}, {5, 1}));
    d.add(line({1000, 1000}, {1010, 1000}));  // far off screen
    Rect screen;
    screen.add({0, 0});
    screen.add({800, 600});
    CHECK_EQ(r.drawDocument(c, d, v, screen), std::size_t(1));
    CHECK_EQ(c.polygons.size(), std::size_t(1));
}

TEST(SceneRenderer, EmptyVisibleRectDrawsEverything) {
    RecordingCanvas c;
    SceneRenderer r;
    Document d;
    d.add(line({1, 1}, {5, 1}));
    d.add(line({1000, 1000}, {1010, 1000}));
    CHECK_EQ(r.drawDocument(c, d, ViewTransform{}, Rect{}), std::size_t(2));
}

TEST(SceneRenderer, EraserCursorScaled) {
    RecordingCanvas c;
    SceneRenderer r;
    ViewTransform v(96);
    v.setZoom(3);
    r.drawEraserCursor(c, {10, 10}, 2.0, v);
    CHECK_EQ(c.circles, 1);
    CHECK_NEAR(c.lastCircleRadius, v.lengthToScreen(2.0), 1e-9);
    CHECK_NEAR(c.lastCircleCentre.x, v.toScreen({10, 10}).x, 1e-9);
}
