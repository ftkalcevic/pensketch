// Draws a document onto a Canvas: committed strokes, the stroke in
// progress, and the eraser cursor. Knows nothing about Direct2D or Win32.
#pragma once

#include <optional>

#include "pensketch/canvas.h"
#include "pensketch/document.h"
#include "pensketch/pressure.h"
#include "pensketch/stroke_geometry.h"
#include "pensketch/view_transform.h"

namespace pensketch {

class SceneRenderer {
public:
    PressureCurve curve;
    OutlineOptions outline;
    Color eraserColor{0.85f, 0.2f, 0.2f, 0.9f};

    // Draws one stroke (document units) transformed to the screen.
    void drawStroke(Canvas& canvas, const Stroke& stroke, const ViewTransform& view) const;

    // Draws all committed strokes whose bounds meet the visible area
    // (screen rectangle, pixels). Returns how many were drawn.
    std::size_t drawDocument(Canvas& canvas, const Document& doc, const ViewTransform& view,
                             const Rect& visibleScreenPx) const;

    void drawEraserCursor(Canvas& canvas, Vec2 docPos, double radiusMm,
                          const ViewTransform& view) const;
};

}  // namespace pensketch
