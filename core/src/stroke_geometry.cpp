#include "pensketch/stroke_geometry.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

namespace {

StrokePoint lerpPoint(const StrokePoint& a, const StrokePoint& b, double t) {
    StrokePoint p;
    p.pos = lerp(a.pos, b.pos, t);
    p.timeMs = a.timeMs + (b.timeMs - a.timeMs) * t;
    p.pressure = a.pressure + (b.pressure - a.pressure) * t;
    p.tiltX = a.tiltX + (b.tiltX - a.tiltX) * t;
    p.tiltY = a.tiltY + (b.tiltY - a.tiltY) * t;
    return p;
}

Vec2 catmullRom(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, double t) {
    const double t2 = t * t;
    const double t3 = t2 * t;
    return (p1 * 2.0 + (p2 - p0) * t + (p0 * 2.0 - p1 * 5.0 + p2 * 4.0 - p3) * t2 +
            (p1 * 3.0 - p0 - p2 * 3.0 + p3) * t3) *
           0.5;
}

}  // namespace

std::vector<StrokePoint> decimate(const std::vector<StrokePoint>& points, double minSpacingMm) {
    if (points.size() <= 2) return points;
    std::vector<StrokePoint> out;
    out.reserve(points.size());
    out.push_back(points.front());
    for (std::size_t i = 1; i + 1 < points.size(); ++i) {
        if (distance(points[i].pos, out.back().pos) >= minSpacingMm) out.push_back(points[i]);
    }
    // Always keep the last point; replace the previous kept point if it is too close.
    if (out.size() > 1 && distance(points.back().pos, out.back().pos) < minSpacingMm)
        out.back() = points.back();
    else
        out.push_back(points.back());
    return out;
}

std::vector<StrokePoint> smoothCatmullRom(const std::vector<StrokePoint>& points,
                                          double maxSpacingMm) {
    if (points.size() < 3 || maxSpacingMm <= 0.0) return points;
    std::vector<StrokePoint> out;
    out.reserve(points.size() * 2);
    const std::size_t n = points.size();
    for (std::size_t i = 0; i + 1 < n; ++i) {
        const Vec2 p1 = points[i].pos;
        const Vec2 p2 = points[i + 1].pos;
        // At the ends, reflect the neighbour to make a phantom control point.
        const Vec2 p0 = i == 0 ? p1 * 2.0 - p2 : points[i - 1].pos;
        const Vec2 p3 = i + 2 < n ? points[i + 2].pos : p2 * 2.0 - p1;
        const double segLen = distance(p1, p2);
        const int steps = std::max(1, static_cast<int>(std::ceil(segLen / maxSpacingMm)));
        out.push_back(points[i]);
        for (int s = 1; s < steps; ++s) {
            const double t = static_cast<double>(s) / steps;
            StrokePoint q = lerpPoint(points[i], points[i + 1], t);
            q.pos = catmullRom(p0, p1, p2, p3, t);
            out.push_back(q);
        }
    }
    out.push_back(points.back());
    return out;
}

std::vector<Vec2> circlePolygon(Vec2 centre, double radius, int segments) {
    segments = std::max(segments, 3);
    std::vector<Vec2> poly;
    poly.reserve(static_cast<std::size_t>(segments));
    for (int i = 0; i < segments; ++i) {
        const double a = 2.0 * kPi * i / segments;
        poly.push_back(centre + Vec2{std::cos(a), std::sin(a)} * radius);
    }
    return poly;
}

std::vector<Vec2> strokeOutline(const Stroke& stroke, const PressureCurve& curve,
                                const OutlineOptions& opts) {
    if (stroke.points.empty()) return {};

    // Remove repeated positions first; they have no direction.
    std::vector<StrokePoint> pts = decimate(stroke.points, 1e-6);
    if (pts.size() == 2 && distance(pts[0].pos, pts[1].pos) < 1e-6) pts.pop_back();
    const int capSeg = std::max(opts.capSegments, 2);

    if (pts.size() == 1) {
        return circlePolygon(pts[0].pos, halfWidthAt(pts[0], stroke.style, curve), capSeg * 2);
    }

    pts = smoothCatmullRom(pts, opts.maxSpacingMm);
    pts = decimate(pts, 1e-6);
    const std::size_t n = pts.size();

    // Direction at each point: average of neighbouring segment directions.
    std::vector<Vec2> normals(n);
    std::vector<double> halfW(n);
    for (std::size_t i = 0; i < n; ++i) {
        Vec2 dir;
        if (i > 0) dir += normalized(pts[i].pos - pts[i - 1].pos);
        if (i + 1 < n) dir += normalized(pts[i + 1].pos - pts[i].pos);
        if (length(dir) < 1e-9) dir = normalized(pts[i].pos - pts[i > 0 ? i - 1 : 0].pos);
        normals[i] = perp(normalized(dir));
        halfW[i] = halfWidthAt(pts[i], stroke.style, curve);
    }

    std::vector<Vec2> poly;
    poly.reserve(n * 2 + static_cast<std::size_t>(capSeg) * 2 + 2);

    // Left side, start to end.
    for (std::size_t i = 0; i < n; ++i) poly.push_back(pts[i].pos + normals[i] * halfW[i]);

    // End cap: half circle from left side round to right side.
    {
        const Vec2 c = pts[n - 1].pos;
        const Vec2 nrm = normals[n - 1];
        const double a0 = std::atan2(nrm.y, nrm.x);
        for (int s = 1; s < capSeg; ++s) {
            const double a = a0 - kPi * s / capSeg;
            poly.push_back(c + Vec2{std::cos(a), std::sin(a)} * halfW[n - 1]);
        }
    }

    // Right side, end to start.
    for (std::size_t i = n; i-- > 0;) poly.push_back(pts[i].pos - normals[i] * halfW[i]);

    // Start cap: half circle from right side round to left side.
    {
        const Vec2 c = pts[0].pos;
        const Vec2 nrm = normals[0] * -1.0;
        const double a0 = std::atan2(nrm.y, nrm.x);
        for (int s = 1; s < capSeg; ++s) {
            const double a = a0 - kPi * s / capSeg;
            poly.push_back(c + Vec2{std::cos(a), std::sin(a)} * halfW[0]);
        }
    }
    return poly;
}

}  // namespace pensketch
