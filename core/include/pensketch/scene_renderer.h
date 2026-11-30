// Draws a document onto a Canvas: ink, fitted geometry, the stroke in
// progress, selection, lasso, constraint suggestions and the eraser cursor.
// Knows nothing about Direct2D or Win32.
#pragma once

#include <optional>
#include <vector>

#include "pensketch/canvas.h"
#include "pensketch/edit.h"
#include "pensketch/document.h"
#include "pensketch/ink_controller.h"
#include "pensketch/pressure.h"
#include "pensketch/stroke_geometry.h"
#include "pensketch/view_transform.h"

namespace pensketch {

enum class DisplayMode : std::uint8_t {
    Ink,             // only the ink
    InkAndGeometry,  // geometry over faded ink (default)
    Geometry,        // geometry, plus ink not yet fitted
};

class SceneRenderer {
public:
    PressureCurve curve;
    OutlineOptions outline;
    DisplayMode mode = DisplayMode::InkAndGeometry;
    bool showConstraints = true;
    std::vector<StrokeId> hiddenStrokes;  // not drawn (shown elsewhere: lifted into 3D)

    Color eraserColor{0.85f, 0.2f, 0.2f, 0.9f};
    Color snapColor{0.1f, 0.6f, 0.25f, 0.95f};
    Color textColor{0.12f, 0.12f, 0.16f, 1.f};
    Color dimensionColor{0.10f, 0.42f, 0.30f, 1.f};
    Color drivenDimensionColor{0.45f, 0.45f, 0.50f, 1.f};
    Color paperColor{0.98f, 0.98f, 0.96f, 1.f};
    double dimensionTextMm = 3.0;  // document mm (the app sets it from mm on the glass)
    Color leaderColor{0.45f, 0.45f, 0.55f, 1.f};  // ring at a line end the pen will join
    double snapRingPx = 9.0;
    double handlePx = 5.0;                      // radius of a drag handle dot
    Color handleColor{0.15f, 0.35f, 0.85f, 1.f};
    Color fadedInkColor{0.75f, 0.75f, 0.78f, 1.f};
    Color constructionColor{0.55f, 0.35f, 0.75f, 1.f};      // construction geometry: thin, dashed
    Color constructionInkColor{0.70f, 0.58f, 0.85f, 1.f};   // ink drawn for construction
    Color selectionColor{0.95f, 0.55f, 0.1f, 1.f};
    Color geometryColor{0.1f, 0.35f, 0.8f, 1.f};
    Color constraintColor{0.45f, 0.45f, 0.5f, 1.f};
    Color suggestionColor{0.1f, 0.55f, 0.25f, 1.f};
    Color rejectedColor{0.7f, 0.7f, 0.7f, 1.f};
    Color previewColor{0.40f, 0.65f, 0.95f, 1.f};  // lighter than the geometry, drawn dashed
    double geometryWidthPx = 2.0;
    double labelRadiusPx = 11.0;            // suggestion labels
    double constraintLabelRadiusPx = 0.0;   // accepted-constraint labels; 0 means 0.7 x labelRadiusPx

    // Draws one stroke (document units) transformed to the screen.
    void drawStroke(Canvas& canvas, const Stroke& stroke, const ViewTransform& view) const;
    void drawStroke(Canvas& canvas, const Stroke& stroke, const ViewTransform& view,
                    const Color& color) const;

    // Draws the committed ink (faded where fitted, highlighted where selected)
    // and the fitted geometry whose bounds meet the visible area (screen
    // pixels; an empty rect draws everything). Returns how many strokes were drawn.
    std::size_t drawDocument(Canvas& canvas, const Document& doc, const ViewTransform& view,
                             const Rect& visibleScreenPx,
                             const std::vector<StrokeId>& selection = {}) const;

    void drawGeometry(Canvas& canvas, const Document& doc, const ViewTransform& view) const;
    // Text items (labels with a dashed leader to their point when they sit away from it).
    void drawTexts(Canvas& canvas, const Document& doc, const ViewTransform& view) const;
    // Dimensions: |<-- 10 mm -->| for lengths, . -- R10 mm -->) for radii.
    void drawDimensions(Canvas& canvas, const Document& doc, const ViewTransform& view) const;
    void drawConstraints(Canvas& canvas, const Document& doc, const ViewTransform& view) const;
    void drawSuggestions(Canvas& canvas, const Document& doc, const std::vector<Suggestion>& suggestions,
                         const std::vector<Vec2>& labelPositions, const ViewTransform& view) const;
    // What accepting the suggestions would give (InkController::preview()):
    // a lighter dashed line over the geometry.
    // 3D clean up's suggestions: each body's edges back on the page (hidden
    // ones dashed and lighter) and its label.
    void drawSuggestions3D(Canvas& canvas, const std::vector<InkController::Suggestion3D>& s,
                           const ViewTransform& view, bool pageEdges = true) const;
    void drawPreview(Canvas& canvas, const std::vector<Primitive>& preview, const ViewTransform& view) const;
    void drawLasso(Canvas& canvas, const std::vector<Vec2>& lasso, const ViewTransform& view) const;
    void drawEraserCursor(Canvas& canvas, Vec2 docPos, double radiusMm,
                          const ViewTransform& view) const;
    // Editing: the selected piece highlighted, and the drag handles.
    void drawSelectedPrimitive(Canvas& canvas, const Primitive& p, const ViewTransform& view) const;
    void drawHandles(Canvas& canvas, const std::vector<Handle>& handles, PrimitiveId selected,
                     const ViewTransform& view, int activeControl = -1) const;
    // Where a dragged point is snapping: a ring on an end, a ring with a dot
    // on a centre, a triangle on a line's middle, dashed guides when lining
    // up, a small cross on a curve.
    void drawSnap(Canvas& canvas, const Snap& snap, const ViewTransform& view) const;
    // Rings at the line and arc ends a stroke will join (auto join).
    void drawSnapTargets(Canvas& canvas, const std::vector<Vec2>& targets, const ViewTransform& view) const;
};

}  // namespace pensketch
