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
    std::vector<std::vector<Vec2>> polylines;
    std::vector<Color> polylineColors;
    int dots = 0;
    std::vector<std::string> labels;
    std::vector<Color> labelColors;
    void strokePolyline(const std::vector<Vec2>& pts, const Color& c, double, bool) override {
        polylines.push_back(pts);
        polylineColors.push_back(c);
    }
    void fillCircle(Vec2, double, const Color&) override { ++dots; }
    void drawLabel(Vec2, double, const std::string& text, const Color&, const Color& disc) override {
        labels.push_back(text);
        labelColors.push_back(disc);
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

namespace {
Document fittedDoc() {
    Document d;
    Stroke s = line({0, 0}, {10, 0});
    const auto sid = d.add(s);
    d.add(line({0, 20}, {10, 20}));  // not fitted
    Primitive p = Primitive::line({0, 0}, {10, 0});
    p.source = sid;
    Constraint c;
    c.type = ConstraintType::Horizontal;
    d.setGeometry({p}, {});
    c.p1 = d.geometry()[0].id;
    d.setGeometry(d.geometry(), {c});
    return d;
}
}  // namespace

TEST(SceneRenderer, InkAndGeometryFadesFittedInk) {
    RecordingCanvas c;
    SceneRenderer r;
    const Document d = fittedDoc();
    CHECK_EQ(r.drawDocument(c, d, ViewTransform{}, Rect{}), std::size_t(2));
    CHECK(c.colors[0] == r.fadedInkColor);            // fitted stroke faded
    CHECK(c.colors[1] == d.strokes()[1].style.color);  // unfitted stroke normal
    CHECK_EQ(c.polylines.size(), std::size_t(1));      // the line
    CHECK_EQ(c.dots, 2);                               // its two ends
    CHECK_EQ(c.labels.size(), std::size_t(1));         // the H constraint
    CHECK_EQ(c.labels[0], std::string("H"));
}

TEST(SceneRenderer, InkModeShowsOnlyInk) {
    RecordingCanvas c;
    SceneRenderer r;
    r.mode = DisplayMode::Ink;
    const Document d = fittedDoc();
    r.drawDocument(c, d, ViewTransform{}, Rect{});
    CHECK_EQ(c.polygons.size(), std::size_t(2));
    CHECK(c.colors[0] == d.strokes()[0].style.color);
    CHECK(c.polylines.empty());
    CHECK(c.labels.empty());
}

TEST(SceneRenderer, GeometryModeHidesFittedInk) {
    RecordingCanvas c;
    SceneRenderer r;
    r.mode = DisplayMode::Geometry;
    r.showConstraints = false;
    const Document d = fittedDoc();
    CHECK_EQ(r.drawDocument(c, d, ViewTransform{}, Rect{}), std::size_t(1));
    CHECK_EQ(c.polylines.size(), std::size_t(1));
    CHECK(c.labels.empty());
}

TEST(SceneRenderer, SelectedInkHighlighted) {
    RecordingCanvas c;
    SceneRenderer r;
    const Document d = fittedDoc();
    r.drawDocument(c, d, ViewTransform{}, Rect{}, {d.strokes()[1].id});
    CHECK(c.colors[1] == r.selectionColor);
}

TEST(SceneRenderer, SuggestionsColouredByState) {
    RecordingCanvas c;
    SceneRenderer r;
    const Document d = fittedDoc();
    Constraint h;
    h.type = ConstraintType::Vertical;
    h.p1 = d.geometry()[0].id;
    std::vector<Suggestion> s{{h, true}, {h, false}};
    r.drawSuggestions(c, d, s, {{1, 1}, {5, 5}}, ViewTransform{});
    CHECK_EQ(c.labels.size(), std::size_t(2));
    CHECK(c.labelColors[0] == r.suggestionColor);
    CHECK(c.labelColors[1] == r.rejectedColor);
}

TEST(SceneRenderer, LassoDrawnClosed) {
    RecordingCanvas c;
    SceneRenderer r;
    r.drawLasso(c, {{0, 0}, {5, 0}, {5, 5}}, ViewTransform{});
    CHECK_EQ(c.polylines.size(), std::size_t(1));
    r.drawLasso(c, {{0, 0}}, ViewTransform{});
    CHECK_EQ(c.polylines.size(), std::size_t(1));
}

namespace {
struct DashCanvas : RecordingCanvas {
    int dashed = 0;
    std::vector<Color> dashColors;
    void strokeDashedPolyline(const std::vector<Vec2>&, const Color& c, double, bool) override {
        ++dashed;
        dashColors.push_back(c);
    }
};
}  // namespace

TEST(SceneRenderer, PreviewIsDrawnDashedInTheLighterColour) {
    SceneRenderer r;
    DashCanvas c;
    ViewTransform v(96);
    Primitive line = Primitive::line({0, 0}, {10, 0});
    Primitive circle = Primitive::circle({20, 0}, 5);
    r.drawPreview(c, {line, circle}, v);
    CHECK_EQ(c.dashed, 2);
    CHECK(c.polylines.empty());  // nothing solid
    for (const auto& col : c.dashColors) CHECK(col.r == r.previewColor.r && col.g == r.previewColor.g && col.b == r.previewColor.b);
}
