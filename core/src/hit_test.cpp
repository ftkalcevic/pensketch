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

}  // namespace pensketch
