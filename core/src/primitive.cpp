#include "pensketch/primitive.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

namespace {
double angleOf(Vec2 v) { return std::atan2(v.y, v.x); }

// Angle in [0, 2*pi).
double wrapPositive(double a) {
    a = std::fmod(a, 2.0 * kPi);
    return a < 0 ? a + 2.0 * kPi : a;
}
}  // namespace

Primitive Primitive::line(Vec2 a, Vec2 b) {
    Primitive p;
    p.kind = PrimitiveKind::Line;
    p.a = a;
    p.b = b;
    return p;
}

Primitive Primitive::circle(Vec2 centre, double radius) {
    Primitive p;
    p.kind = PrimitiveKind::Circle;
    p.centre = centre;
    p.radius = radius;
    return p;
}

Primitive Primitive::arcThrough(Vec2 a, Vec2 m, Vec2 b) {
    const double d = 2.0 * (a.x * (m.y - b.y) + m.x * (b.y - a.y) + b.x * (a.y - m.y));
    const double scale = std::max({distance(a, m), distance(m, b), distance(a, b), 1e-9});
    if (std::fabs(d) < 1e-9 * scale * scale) return line(a, b);
    const double a2 = dot(a, a), m2 = dot(m, m), b2 = dot(b, b);
    const Vec2 c{(a2 * (m.y - b.y) + m2 * (b.y - a.y) + b2 * (a.y - m.y)) / d,
                 (a2 * (b.x - m.x) + m2 * (a.x - b.x) + b2 * (m.x - a.x)) / d};
    Primitive p;
    p.kind = PrimitiveKind::Arc;
    p.a = a;
    p.b = b;
    p.centre = c;
    p.radius = distance(a, c);
    const double sAB = wrapPositive(angleOf(b - c) - angleOf(a - c));
    const double sAM = wrapPositive(angleOf(m - c) - angleOf(a - c));
    p.ccw = sAM <= sAB;
    return p;
}

bool Primitive::operator==(const Primitive& o) const {
    return id == o.id && kind == o.kind && a == o.a && b == o.b && centre == o.centre &&
           radius == o.radius && ccw == o.ccw && source == o.source && construction == o.construction;
}

double sweep(const Primitive& p) {
    switch (p.kind) {
        case PrimitiveKind::Circle: return 2.0 * kPi;
        case PrimitiveKind::Line: return 0.0;
        case PrimitiveKind::Arc: {
            const double s = wrapPositive(angleOf(p.b - p.centre) - angleOf(p.a - p.centre));
            return p.ccw ? s : s - 2.0 * kPi;
        }
    }
    return 0.0;
}

double length(const Primitive& p) {
    switch (p.kind) {
        case PrimitiveKind::Line: return distance(p.a, p.b);
        case PrimitiveKind::Arc: return std::fabs(sweep(p)) * p.radius;
        case PrimitiveKind::Circle: return 2.0 * kPi * p.radius;
    }
    return 0.0;
}

Vec2 pointAt(const Primitive& p, double t) {
    switch (p.kind) {
        case PrimitiveKind::Line: return lerp(p.a, p.b, t);
        case PrimitiveKind::Arc: {
            const double ang = angleOf(p.a - p.centre) + sweep(p) * t;
            return p.centre + Vec2{std::cos(ang), std::sin(ang)} * p.radius;
        }
        case PrimitiveKind::Circle: {
            const double ang = 2.0 * kPi * t;
            return p.centre + Vec2{std::cos(ang), std::sin(ang)} * p.radius;
        }
    }
    return {};
}

Vec2 pointOf(const Primitive& p, PointRef r) {
    switch (r) {
        case PointRef::Start: return p.kind == PrimitiveKind::Circle ? p.centre : p.a;
        case PointRef::End: return p.kind == PrimitiveKind::Circle ? p.centre : p.b;
        case PointRef::Centre:
            return p.kind == PrimitiveKind::Line ? (p.a + p.b) * 0.5 : p.centre;
    }
    return {};
}

Vec2 tangentAt(const Primitive& p, PointRef r) {
    if (p.kind == PrimitiveKind::Line) return normalized(p.b - p.a);
    const Vec2 pt = r == PointRef::End ? p.b : p.a;
    const Vec2 radial = normalized(pt - p.centre);
    // Travelling with increasing angle in a y-down frame: perp() gives (-y, x),
    // which is the direction of increasing atan2 angle.
    const Vec2 t = perp(radial);
    return (p.kind == PrimitiveKind::Arc && !p.ccw) ? t * -1.0 : t;
}

std::vector<Vec2> toPolyline(const Primitive& p, double maxSegmentMm) {
    if (p.kind == PrimitiveKind::Line) return {p.a, p.b};
    const double len = length(p);
    const int minSeg = p.kind == PrimitiveKind::Circle ? 24 : 4;
    const int n = std::clamp(static_cast<int>(std::ceil(len / std::max(maxSegmentMm, 1e-3))), minSeg, 2000);
    std::vector<Vec2> out;
    out.reserve(static_cast<std::size_t>(n) + 1);
    for (int i = 0; i <= n; ++i) out.push_back(pointAt(p, static_cast<double>(i) / n));
    if (p.kind == PrimitiveKind::Arc) {
        out.front() = p.a;  // exact ends
        out.back() = p.b;
    }
    return out;
}

double distanceTo(const Primitive& p, Vec2 q) {
    switch (p.kind) {
        case PrimitiveKind::Line: return distancePointSegment(q, p.a, p.b);
        case PrimitiveKind::Circle: return std::fabs(distance(q, p.centre) - p.radius);
        case PrimitiveKind::Arc: {
            // On the arc's angular range: radial distance; otherwise the nearer end.
            const double s = sweep(p);
            double rel = wrapPositive(angleOf(q - p.centre) - angleOf(p.a - p.centre));
            const bool inside = s >= 0 ? rel <= s : (2.0 * kPi - rel) <= -s || rel == 0;
            if (inside && distance(q, p.centre) > 0) return std::fabs(distance(q, p.centre) - p.radius);
            return std::min(distance(q, p.a), distance(q, p.b));
        }
    }
    return 0.0;
}

Rect bounds(const Primitive& p) {
    Rect r;
    for (Vec2 v : toPolyline(p, std::max(length(p) / 64.0, 1e-3))) r.add(v);
    return r;
}

}  // namespace pensketch
