#include "pensketch/scene_renderer.h"

#include <algorithm>

namespace pensketch {

void SceneRenderer::drawStroke(Canvas& canvas, const Stroke& stroke,
                               const ViewTransform& view) const {
    // Keep the outline resolution about half a pixel on screen.
    OutlineOptions opts = outline;
    opts.maxSpacingMm = std::max(view.lengthToDocument(0.75), 1e-3);
    std::vector<Vec2> poly = strokeOutline(stroke, curve, opts);
    if (poly.empty()) return;
    for (auto& p : poly) p = view.toScreen(p);
    canvas.fillPolygon(poly, stroke.style.color);
}

std::size_t SceneRenderer::drawDocument(Canvas& canvas, const Document& doc,
                                        const ViewTransform& view,
                                        const Rect& visibleScreenPx) const {
    Rect visibleDoc;
    if (!visibleScreenPx.empty()) {
        visibleDoc.add(view.toDocument({visibleScreenPx.minX, visibleScreenPx.minY}));
        visibleDoc.add(view.toDocument({visibleScreenPx.maxX, visibleScreenPx.maxY}));
    }
    std::size_t drawn = 0;
    for (const auto& s : doc.strokes()) {
        if (!visibleDoc.empty() &&
            !s.bounds().inflated(s.style.widthMm).intersects(visibleDoc))
            continue;
        drawStroke(canvas, s, view);
        ++drawn;
    }
    return drawn;
}

void SceneRenderer::drawEraserCursor(Canvas& canvas, Vec2 docPos, double radiusMm,
                                     const ViewTransform& view) const {
    canvas.strokeCircle(view.toScreen(docPos), view.lengthToScreen(radiusMm), eraserColor, 1.5);
}

}  // namespace pensketch
