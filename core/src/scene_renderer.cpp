#include "pensketch/scene_renderer.h"

#include "pensketch/dimension.h"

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
        if (!hiddenStrokes.empty() && std::find(hiddenStrokes.begin(), hiddenStrokes.end(), s.id) != hiddenStrokes.end()) continue;
        if (!visibleDoc.empty() && !s.bounds().inflated(s.style.widthMm).intersects(visibleDoc)) continue;
        const bool selected = std::find(selection.begin(), selection.end(), s.id) != selection.end();
        const bool converted = mode != DisplayMode::Ink && (doc.isConverted(s.id) || s.solid != 0);
        if (converted && mode == DisplayMode::Geometry && !selected) continue;
        drawStroke(canvas, s, view,
                   selected    ? selectionColor
                   : converted ? fadedInkColor
                   : s.construction ? constructionInkColor
                                    : s.style.color);
        ++drawn;
    }
    if (mode != DisplayMode::Ink) {
        drawGeometry(canvas, doc, view);
        if (showConstraints) drawConstraints(canvas, doc, view);
    }
    if (mode != DisplayMode::Ink) drawDimensions(canvas, doc, view);
    drawTexts(canvas, doc, view);
    return drawn;
}

void SceneRenderer::drawGeometry(Canvas& canvas, const Document& doc, const ViewTransform& view) const {
    const double seg = view.lengthToDocument(3.0);
    for (const auto& p : doc.geometry()) {
        if (p.construction) {
            // A guide: thin and dashed, in its own colour.
            canvas.strokeDashedPolyline(toScreen(toPolyline(p, seg), view), constructionColor, geometryWidthPx * 0.6,
                                        p.kind == PrimitiveKind::Circle);
            if (p.hasEnds()) {
                canvas.fillCircle(view.toScreen(p.a), geometryWidthPx, constructionColor);
                canvas.fillCircle(view.toScreen(p.b), geometryWidthPx, constructionColor);
            }
            if (p.isRound()) canvas.fillCircle(view.toScreen(p.centre), geometryWidthPx * 0.8, constructionColor);
            continue;
        }
        canvas.strokePolyline(toScreen(toPolyline(p, seg), view), geometryColor, geometryWidthPx,
                              p.kind == PrimitiveKind::Circle);
        if (p.hasEnds()) {
            canvas.fillCircle(view.toScreen(p.a), geometryWidthPx * 1.5, geometryColor);
            canvas.fillCircle(view.toScreen(p.b), geometryWidthPx * 1.5, geometryColor);
        }
        if (p.isRound()) canvas.fillCircle(view.toScreen(p.centre), geometryWidthPx, geometryColor);
    }
}

void SceneRenderer::drawTexts(Canvas& canvas, const Document& doc, const ViewTransform& view) const {
    for (const auto& t : doc.texts()) {
        TextItem at = t;
        at.anchor = textAnchorIn(t, doc.geometry());
        const Rect b = textBounds(at);
        Rect s;
        s.add(view.toScreen({b.minX, b.minY}));
        s.add(view.toScreen({b.maxX, b.maxY}));
        // The font size that makes a line about the text's height.
        canvas.drawTextLeft(s, t.text, view.lengthToScreen(t.heightMm) * kTextEmPerHeight, textColor,
                            t.font.empty() ? kDefaultTextFont : t.font, t.bold, t.italic);
        if (t.attachedTo)
            if (const Primitive* p = doc.findPrimitive(t.attachedTo->id)) {
                const Vec2 q = pointOf(*p, t.attachedTo->ref);
                if (!b.inflated(t.heightMm).contains(q)) {
                    // Leader from the point to the nearest corner-ish spot of the text box.
                    const Vec2 e{std::clamp(q.x, b.minX, b.maxX), std::clamp(q.y, b.minY, b.maxY)};
                    canvas.strokeDashedPolyline({view.toScreen(q), view.toScreen(e)}, leaderColor, 1.0, false);
                    canvas.fillCircle(view.toScreen(q), 2.0, leaderColor);
                }
            }
    }
}

void SceneRenderer::drawDimensions(Canvas& canvas, const Document& doc, const ViewTransform& view) const {
    for (const auto& c : doc.constraints()) {
        if (!isDimension(c.type)) continue;
        const DimensionLayout L = layoutDimension(c, doc.geometry(), dimensionTextMm);
        if (!L.ok) continue;
        const Color col = c.driven ? drivenDimensionColor : dimensionColor;
        // Pieces that run on from one another (an angle's arc) are drawn as one line.
        std::vector<Vec2> run;
        for (std::size_t i = 0; i < L.lines.size(); ++i) {
            const auto& ln = L.lines[i];
            if (run.empty()) run.push_back(view.toScreen(ln[0]));
            run.push_back(view.toScreen(ln[1]));
            const bool next = i + 1 < L.lines.size() && distance(L.lines[i + 1][0], ln[1]) < 1e-9;
            if (!next) {
                canvas.strokePolyline(run, col, 1.2, false);
                run.clear();
            }
        }
        for (const auto& a : L.arrows)
            canvas.fillPolygon({view.toScreen(a[0]), view.toScreen(a[1]), view.toScreen(a[2])}, col);
        for (Vec2 d : L.dots) canvas.fillCircle(view.toScreen(d), 2.5, col);
        // Horizontal text (never upside down) on a patch of paper.
        Rect box;
        box.add(view.toScreen(L.textCentre - Vec2{0.5 * L.textWidth, 0.5 * L.textHeight}));
        box.add(view.toScreen(L.textCentre + Vec2{0.5 * L.textWidth, 0.5 * L.textHeight}));
        canvas.fillRect(box.inflated(1.0), paperColor);
        canvas.drawText(box.inflated(2.0), L.text, view.lengthToScreen(L.textHeight) * kTextEmPerHeight, col,
                        Canvas::Font::Ui);
    }
}

void SceneRenderer::drawConstraints(Canvas& canvas, const Document& doc, const ViewTransform& view) const {
    const double r = constraintLabelRadiusPx > 0 ? constraintLabelRadiusPx : labelRadiusPx * 0.7;
    std::vector<Vec2> at;
    std::vector<const Constraint*> which;
    for (const auto& c : doc.constraints()) {
        if (c.type == ConstraintType::Coincident) continue;  // the shared end dot shows these
        if (isDimension(c.type)) continue;                   // drawn as dimensions
        at.push_back(view.toScreen(constraintAnchor(doc.geometry(), c)) + Vec2{r * 1.6, r * 1.6});
        which.push_back(&c);
    }
    at = spreadLabels(std::move(at), r * 2.2);  // side by side, not on top of each other
    for (std::size_t i = 0; i < at.size(); ++i)
        canvas.drawLabel(at[i], r, constraintSymbol(which[i]->type), Color{1, 1, 1, 1}, constraintColor);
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

void SceneRenderer::drawSuggestions3D(Canvas& canvas, const std::vector<InkController::Suggestion3D>& list,
                                      const ViewTransform& view, bool pageEdges) const {
    for (const auto& s : list) {
        const Body3D& b = s.shown();
        const bool on = s.state != 2;
        const Color col = on ? suggestionColor : rejectedColor;
        const Color faint{col.r, col.g, col.b, col.a * 0.55f};
        if (pageEdges)
            for (const auto& e : b.hidden)
            canvas.strokeDashedPolyline({view.toScreen(e[0]), view.toScreen(e[1])}, faint, 1.2, false);
        if (pageEdges)
            for (const auto& e : b.visible)
                canvas.strokePolyline({view.toScreen(e[0]), view.toScreen(e[1])}, col, on ? 2.2 : 1.2, false);
        canvas.drawLabel(view.toScreen(b.labelAt), labelRadiusPx, s.state == 1 ? "\xC2\xBD" : "3D", Color{1, 1, 1, 1}, col);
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

void SceneRenderer::drawSelectedPrimitive(Canvas& canvas, const Primitive& p, const ViewTransform& view) const {
    const double seg = view.lengthToDocument(3.0);
    canvas.strokePolyline(toScreen(toPolyline(p, seg), view), selectionColor, geometryWidthPx * 2.5,
                          p.kind == PrimitiveKind::Circle);
    if (p.kind == PrimitiveKind::Spline && p.ctrl.size() >= 2)  // its control polygon
        canvas.strokeDashedPolyline(toScreen(p.ctrl, view), handleColor, 1.0, p.closed);
}

void SceneRenderer::drawSnap(Canvas& canvas, const Snap& s, const ViewTransform& view) const {
    const Vec2 at = view.toScreen(s.pos);
    const double r = snapRingPx;
    const double w = std::max(1.5, r * 0.22);
    switch (s.kind) {
        case SnapKind::End:
            canvas.strokeCircle(at, r, snapColor, w);
            break;
        case SnapKind::Centre:
            canvas.strokeCircle(at, r, snapColor, w);
            canvas.fillCircle(at, r * 0.3, snapColor);
            break;
        case SnapKind::Midpoint:
            canvas.strokePolyline({at + Vec2{0, -r}, at + Vec2{0.87 * r, 0.5 * r}, at + Vec2{-0.87 * r, 0.5 * r}},
                                  snapColor, w, true);
            break;
        case SnapKind::Align:
            if (s.alignX) canvas.strokeDashedPolyline({view.toScreen(*s.alignX), at}, snapColor, 1.0, false);
            if (s.alignY) canvas.strokeDashedPolyline({view.toScreen(*s.alignY), at}, snapColor, 1.0, false);
            canvas.fillCircle(at, r * 0.25, snapColor);
            break;
        case SnapKind::OnCurve:
            canvas.strokePolyline({at + Vec2{-r * 0.6, -r * 0.6}, at + Vec2{r * 0.6, r * 0.6}}, snapColor, w, false);
            canvas.strokePolyline({at + Vec2{-r * 0.6, r * 0.6}, at + Vec2{r * 0.6, -r * 0.6}}, snapColor, w, false);
            break;
        default: {
            // A relation to another piece: its guides (the reference line,
            // extended), and labels saying what will hold.
            for (const auto& gd : s.guides) {
                const Vec2 a = gd[0], b = gd[1];
                const Vec2 u = distance(a, b) > 1e-9 ? normalized(b - a) : Vec2{1, 0};
                const double ext = view.lengthToDocument(r * 4.0);
                canvas.strokeDashedPolyline({view.toScreen(a - u * ext), view.toScreen(b + u * ext)}, snapColor, 1.2, false);
            }
            canvas.fillCircle(at, r * 0.3, snapColor);
            for (const auto& [pos, text] : s.marks)
                canvas.drawLabel(view.toScreen(pos), r * 0.9, text, Color{1, 1, 1, 1}, snapColor);
            break;
        }
    }
}

void SceneRenderer::drawHandles(Canvas& canvas, const std::vector<Handle>& handles, PrimitiveId selected,
                                const ViewTransform& view, int activeControl) const {
    for (const auto& h : handles) {
        const Vec2 at = view.toScreen(h.pos);
        const bool mine = h.id == selected;
        if (mine && h.kind == HandleKind::Control && h.index == activeControl) {  // the picked control point
            canvas.fillCircle(at, handlePx * 1.6, selectionColor);
            canvas.strokeCircle(at, handlePx * 1.6, handleColor, 2.0);
            continue;
        }
        const bool end = h.kind == HandleKind::Start || h.kind == HandleKind::End;
        const double r = mine ? handlePx * 1.3 : handlePx;
        canvas.fillCircle(at, r, Color{1, 1, 1, 1});
        canvas.strokeCircle(at, r, handleColor, mine ? 2.0 : 1.5);
        if (!end) canvas.fillCircle(at, r * 0.45, handleColor);  // middle, centre, rim
    }
}

void SceneRenderer::drawSnapTargets(Canvas& canvas, const std::vector<Vec2>& targets,
                                    const ViewTransform& view) const {
    for (Vec2 t : targets) {
        canvas.strokeCircle(view.toScreen(t), snapRingPx, snapColor, std::max(1.5, snapRingPx * 0.22));
        canvas.fillCircle(view.toScreen(t), snapRingPx * 0.25, snapColor);
    }
}

}  // namespace pensketch
