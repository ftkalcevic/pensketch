#include "pensketch/scene_renderer.h"

#include <algorithm>

namespace pensketch {

namespace {
std::vector<Vec2> toScreen(const std::vector<Vec2>& pts, const ViewTransform& view) {
    std::vector<Vec2> out;
    out.reserve(pts.size());
    for (Vec2 p : pts) out.push_back(view.toScreen(p));
    return out;
}
}  // namespace

void SceneRenderer::drawStroke(Canvas& canvas, const Stroke& stroke, const ViewTransform& view) const {
    drawStroke(canvas, stroke, view, stroke.style.color);
}

void SceneRenderer::drawStroke(Canvas& canvas, const Stroke& stroke, const ViewTransform& view,
                               const Color& color) const {
    // Keep the outline resolution about half a pixel on screen.
    OutlineOptions opts = outline;
    opts.maxSpacingMm = std::max(view.lengthToDocument(0.75), 1e-3);
    std::vector<Vec2> poly = strokeOutline(stroke, curve, opts);
    if (poly.empty()) return;
    for (auto& p : poly) p = view.toScreen(p);
    canvas.fillPolygon(poly, color);
}

std::size_t SceneRenderer::drawDocument(Canvas& canvas, const Document& doc, const ViewTransform& view,
                                        const Rect& visibleScreenPx,
                                        const std::vector<StrokeId>& selection) const {
    Rect visibleDoc;
    if (!visibleScreenPx.empty()) {
        visibleDoc.add(view.toDocument({visibleScreenPx.minX, visibleScreenPx.minY}));
        visibleDoc.add(view.toDocument({visibleScreenPx.maxX, visibleScreenPx.maxY}));
    }
    std::size_t drawn = 0;
    for (const auto& s : doc.strokes()) {
        if (!visibleDoc.empty() && !s.bounds().inflated(s.style.widthMm).intersects(visibleDoc)) continue;
        const bool selected = std::find(selection.begin(), selection.end(), s.id) != selection.end();
        const bool converted = mode != DisplayMode::Ink && doc.isConverted(s.id);
        if (converted && mode == DisplayMode::Geometry && !selected) continue;
        drawStroke(canvas, s, view, selected ? selectionColor : converted ? fadedInkColor : s.style.color);
        ++drawn;
    }
    if (mode != DisplayMode::Ink) {
        drawGeometry(canvas, doc, view);
        if (showConstraints) drawConstraints(canvas, doc, view);
    }
    return drawn;
}

void SceneRenderer::drawGeometry(Canvas& canvas, const Document& doc, const ViewTransform& view) const {
    const double seg = view.lengthToDocument(3.0);
    for (const auto& p : doc.geometry()) {
        canvas.strokePolyline(toScreen(toPolyline(p, seg), view), geometryColor, geometryWidthPx,
                              p.kind == PrimitiveKind::Circle);
        if (p.hasEnds()) {
            canvas.fillCircle(view.toScreen(p.a), geometryWidthPx * 1.5, geometryColor);
            canvas.fillCircle(view.toScreen(p.b), geometryWidthPx * 1.5, geometryColor);
        }
        if (p.kind != PrimitiveKind::Line) canvas.fillCircle(view.toScreen(p.centre), geometryWidthPx, geometryColor);
    }
}

void SceneRenderer::drawConstraints(Canvas& canvas, const Document& doc, const ViewTransform& view) const {
    const double r = constraintLabelRadiusPx > 0 ? constraintLabelRadiusPx : labelRadiusPx * 0.7;
    for (const auto& c : doc.constraints()) {
        if (c.type == ConstraintType::Coincident) continue;  // the shared end dot shows these
        const Vec2 at = view.toScreen(constraintAnchor(doc.geometry(), c)) + Vec2{r * 1.6, r * 1.6};
        canvas.drawLabel(at, r, constraintSymbol(c.type), Color{1, 1, 1, 1}, constraintColor);
    }
}

void SceneRenderer::drawSuggestions(Canvas& canvas, const Document& doc, const std::vector<Suggestion>& suggestions,
                                    const std::vector<Vec2>& labels, const ViewTransform& view) const {
    for (std::size_t i = 0; i < suggestions.size() && i < labels.size(); ++i) {
        const Suggestion& s = suggestions[i];
        const Color col = s.accepted ? suggestionColor : rejectedColor;
        const Vec2 anchor = view.toScreen(constraintAnchor(doc.geometry(), s.constraint));
        const Vec2 at = view.toScreen(labels[i]);
        canvas.strokePolyline({anchor, at}, col, 1.0, false);
        canvas.drawLabel(at, labelRadiusPx, constraintSymbol(s.constraint.type), Color{1, 1, 1, 1}, col);
    }
}

void SceneRenderer::drawPreview(Canvas& canvas, const std::vector<Primitive>& preview,
                                const ViewTransform& view) const {
    const double seg = view.lengthToDocument(3.0);
    for (const auto& p : preview)
        canvas.strokeDashedPolyline(toScreen(toPolyline(p, seg), view), previewColor, geometryWidthPx * 0.9,
                                    p.kind == PrimitiveKind::Circle);
}

void SceneRenderer::drawLasso(Canvas& canvas, const std::vector<Vec2>& lasso, const ViewTransform& view) const {
    if (lasso.size() < 2) return;
    canvas.strokePolyline(toScreen(lasso, view), selectionColor, 1.5, true);
}

void SceneRenderer::drawEraserCursor(Canvas& canvas, Vec2 docPos, double radiusMm,
                                     const ViewTransform& view) const {
    canvas.strokeCircle(view.toScreen(docPos), view.lengthToScreen(radiusMm), eraserColor, 1.5);
}

}  // namespace pensketch
