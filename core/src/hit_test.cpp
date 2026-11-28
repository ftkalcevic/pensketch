#include "pensketch/hit_test.h"

#include <algorithm>

#include "pensketch/stroke_geometry.h"

namespace pensketch {

bool eraserHitsStroke(const Stroke& stroke, Vec2 a, Vec2 b, double eraserRadiusMm,
                      const PressureCurve& curve) {
    const auto& pts = stroke.points;
    if (pts.empty()) return false;

    // Quick reject on bounding boxes, widened by the largest possible reach.
    const double maxHalf = 0.5 * stroke.style.widthMm;
    Rect sweep;
    sweep.add(a);
    sweep.add(b);
    if (!stroke.bounds().inflated(maxHalf + eraserRadiusMm).intersects(sweep)) return false;

    if (pts.size() == 1) {
        const double reach = eraserRadiusMm + halfWidthAt(pts[0], stroke.style, curve);
        return distancePointSegment(pts[0].pos, a, b) <= reach;
    }
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        const double half = std::max(halfWidthAt(pts[i], stroke.style, curve),
                                     halfWidthAt(pts[i + 1], stroke.style, curve));
        if (distanceSegmentSegment(pts[i].pos, pts[i + 1].pos, a, b) <= eraserRadiusMm + half)
            return true;
    }
    return false;
}

std::vector<StrokeId> strokesHitByEraser(const Document& doc, Vec2 a, Vec2 b,
                                         double eraserRadiusMm, const PressureCurve& curve) {
    std::vector<StrokeId> ids;
    for (const auto& s : doc.strokes())
        if (eraserHitsStroke(s, a, b, eraserRadiusMm, curve)) ids.push_back(s.id);
    return ids;
}

bool eraserHitsPrimitive(const Primitive& prim, Vec2 a, Vec2 b, double eraserRadiusMm) {
    Rect sweepBox;
    sweepBox.add(a);
    sweepBox.add(b);
    if (!bounds(prim).inflated(eraserRadiusMm).intersects(sweepBox)) return false;
    const auto pts = toPolyline(prim, std::max(eraserRadiusMm * 0.5, 0.05));
    for (std::size_t i = 0; i + 1 < pts.size(); ++i)
        if (distanceSegmentSegment(pts[i], pts[i + 1], a, b) <= eraserRadiusMm) return true;
    return false;
}

bool pointInPolygon(Vec2 p, const std::vector<Vec2>& poly) {
    bool inside = false;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const Vec2 a = poly[i], b = poly[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)
            inside = !inside;
    }
    return inside;
}

std::vector<StrokeId> strokesInLasso(const Document& doc, const std::vector<Vec2>& lasso, double fraction) {
    std::vector<StrokeId> ids;
    if (lasso.size() < 3) return ids;
    Rect box;
    for (Vec2 v : lasso) box.add(v);
    for (const auto& s : doc.strokes()) {
        if (s.points.empty() || !s.bounds().intersects(box)) continue;
        std::size_t in = 0;
        for (const auto& p : s.points)
            if (pointInPolygon(p.pos, lasso)) ++in;
        if (static_cast<double>(in) >= fraction * static_cast<double>(s.points.size())) ids.push_back(s.id);
    }
    return ids;
}

StrokeId nearestStroke(const Document& doc, Vec2 p, double maxDistMm, const PressureCurve& curve) {
    StrokeId best = 0;
    double bestD = maxDistMm;
    for (const auto& s : doc.strokes()) {
        if (!s.bounds().inflated(maxDistMm + s.style.widthMm).contains(p)) continue;
        for (std::size_t i = 0; i < s.points.size(); ++i) {
            const Vec2 a = s.points[i].pos;
            const Vec2 b = s.points[i + 1 < s.points.size() ? i + 1 : i].pos;
            const double d = distancePointSegment(p, a, b) - halfWidthAt(s.points[i], s.style, curve);
            if (d <= bestD) { bestD = d; best = s.id; }
        }
    }
    return best;
}

}  // namespace pensketch
