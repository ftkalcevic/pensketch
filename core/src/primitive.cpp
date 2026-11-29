#include "pensketch/primitive.h"

#include <algorithm>
#include <cmath>

#include "pensketch/spline.h"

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

Primitive Primitive::spline(std::vector<Vec2> ctrl, bool closed) {
    Primitive p;
    p.kind = PrimitiveKind::Spline;
    p.ctrl = std::move(ctrl);
    p.closed = closed;
    p.syncEnds();
    return p;
}

void Primitive::syncEnds() {
    if (kind != PrimitiveKind::Spline || ctrl.empty()) return;
    a = closed ? splinePoint(ctrl, true, 0.0) : ctrl.front();
    b = closed ? a : ctrl.back();
    // A rough centre, for labels and the like.
    Vec2 s{0, 0};
    for (Vec2 c : ctrl) s = s + c;
    centre = s / static_cast<double>(ctrl.size());
}

bool Primitive::operator==(const Primitive& o) const {
    return id == o.id && kind == o.kind && a == o.a && b == o.b && centre == o.centre &&
           radius == o.radius && ccw == o.ccw && source == o.source && alsoFrom == o.alsoFrom &&
           construction == o.construction && ctrl == o.ctrl && closed == o.closed;
}

bool Primitive::from(StrokeId s) const {
    if (source == s) return true;
    for (StrokeId x : alsoFrom)
        if (x == s) return true;
    return false;
}

Primitive withEndAt(const Primitive& p, PointRef r, Vec2 q) {
    if (p.kind == PrimitiveKind::Line) {
        Primitive out = p;
        (r == PointRef::Start ? out.a : out.b) = q;
        return out;
    }
    if (p.kind == PrimitiveKind::Spline) {
        // Move the end control point and its neighbour together: the end keeps its direction.
        Primitive out = p;
        const std::size_t n = out.ctrl.size();
        if (out.closed || n < 2) return out;
        const std::size_t e = r == PointRef::Start ? 0 : n - 1, nb = r == PointRef::Start ? 1 : n - 2;
        const Vec2 delta = q - out.ctrl[e];
        out.ctrl[e] = q;
        if (n >= 4) out.ctrl[nb] = out.ctrl[nb] + delta;
        out.syncEnds();
        return out;
    }
    if (p.kind != PrimitiveKind::Arc) return p;
    const Vec2 mid = pointAt(p, 0.5);
    Primitive out = r == PointRef::Start ? Primitive::arcThrough(q, mid, p.b) : Primitive::arcThrough(p.a, mid, q);
    out.id = p.id;
    out.source = p.source;
    out.alsoFrom = p.alsoFrom;
    out.construction = p.construction;
    return out;
}

namespace {
double splineLength(const Primitive& p) {
    double len = 0;
    Vec2 prev = pointAt(p, 0.0);
    for (int i = 1; i <= 256; ++i) {
        const Vec2 q = pointAt(p, i / 256.0);
        len += distance(prev, q);
        prev = q;
    }
    return len;
}
}  // namespace

double sweep(const Primitive& p) {
    switch (p.kind) {
        case PrimitiveKind::Circle: return 2.0 * kPi;
        case PrimitiveKind::Line:
        case PrimitiveKind::Spline: return 0.0;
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
        case PrimitiveKind::Spline: return splineLength(p);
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
        case PrimitiveKind::Spline:
            return splinePoint(p.ctrl, p.closed, p.closed ? t - std::floor(t) : t);
    }
    return {};
}

Vec2 pointOf(const Primitive& p, PointRef r) {
    switch (r) {
        case PointRef::Start: return p.kind == PrimitiveKind::Circle ? p.centre : p.a;
        case PointRef::End: return p.kind == PrimitiveKind::Circle ? p.centre : p.b;
        case PointRef::Centre:
        case PointRef::Whole:
            if (p.kind == PrimitiveKind::Spline) return pointAt(p, 0.5);
            return p.kind == PrimitiveKind::Line ? (p.a + p.b) * 0.5 : p.centre;
    }
    return {};
}

Vec2 tangentAt(const Primitive& p, PointRef r) {
    if (p.kind == PrimitiveKind::Line) return normalized(p.b - p.a);
    if (p.kind == PrimitiveKind::Spline) {
        // Clamped: the curve leaves along the first leg of the control polygon.
        const std::size_t n = p.ctrl.size();
        if (!p.closed && n >= 2) {
            const Vec2 d = r == PointRef::End ? p.ctrl[n - 1] - p.ctrl[n - 2] : p.ctrl[1] - p.ctrl[0];
            if (length(d) > 1e-12) return normalized(d);
        }
        const double t = r == PointRef::End ? 1.0 : 0.0, h = 1e-4;
        return normalized(r == PointRef::End ? pointAt(p, t) - pointAt(p, t - h) : pointAt(p, t + h) - pointAt(p, t));
    }
    const Vec2 pt = r == PointRef::End ? p.b : p.a;
    const Vec2 radial = normalized(pt - p.centre);
    // Travelling with increasing angle in a y-down frame: perp() gives (-y, x),
    // which is the direction of increasing atan2 angle.
    const Vec2 t = perp(radial);
    return (p.kind == PrimitiveKind::Arc && !p.ccw) ? t * -1.0 : t;
}

std::vector<Vec2> toPolyline(const Primitive& p, double maxSegmentMm) {
    if (p.kind == PrimitiveKind::Line) return {p.a, p.b};
    if (p.kind == PrimitiveKind::Spline) {
        const int n = std::clamp(static_cast<int>(std::ceil(length(p) / std::max(maxSegmentMm, 1e-3))), 48, 2000);
        std::vector<Vec2> out;
        for (int i = 0; i <= n; ++i) out.push_back(pointAt(p, p.closed && i == n ? 0.0 : static_cast<double>(i) / n));
        if (!p.closed && !p.ctrl.empty()) {
            out.front() = p.ctrl.front();
            out.back() = p.ctrl.back();
        }
        return out;
    }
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
        case PrimitiveKind::Spline: {
            const auto poly = toPolyline(p, std::max(length(p) / 400.0, 1e-3));
            double best = 1e300;
            for (std::size_t i = 0; i + 1 < poly.size(); ++i) best = std::min(best, distancePointSegment(q, poly[i], poly[i + 1]));
            return best;
        }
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
