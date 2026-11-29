#include "pensketch/continuation.h"

#include <cmath>

namespace pensketch {

namespace {

double angleBetweenDeg(Vec2 u, Vec2 v) {
    const double c = dot(normalized(u), normalized(v));
    return std::acos(std::fmax(-1.0, std::fmin(1.0, c))) * 180.0 / kPi;
}

bool isLine(const Primitive& p) { return p.kind == PrimitiveKind::Line; }

// Arc with centre c through a, ending at the circle point nearest endNear,
// turning the way that leaves a along dir.
Primitive arcFrom(Vec2 a, Vec2 dir, Vec2 c, Vec2 endNear) {
    Primitive p;
    p.kind = PrimitiveKind::Arc;
    p.a = a;
    p.centre = c;
    p.radius = distance(a, c);
    const Vec2 toEnd = endNear - c;
    p.b = length(toEnd) > 1e-12 ? c + normalized(toEnd) * p.radius : a;
    // Increasing-angle travel at a is perp(a - c) (see tangentAt).
    p.ccw = dot(perp(normalized(a - c)), dir) >= 0;
    return p;
}

Constraint make(ConstraintType t, PrimitiveId p1, PointRef r1, PrimitiveId p2, PointRef r2) {
    Constraint c;
    c.type = t;
    c.p1 = p1;
    c.r1 = r1;
    c.p2 = p2;
    c.r2 = r2;
    return c;
}

}  // namespace

std::optional<EndPoint> nearestEnd(const std::vector<Primitive>& geometry, Vec2 p, double maxDist) {
    std::optional<EndPoint> best;
    double bestD = maxDist;
    for (const auto& g : geometry) {
        if (!g.hasEnds()) continue;
        for (PointRef r : {PointRef::Start, PointRef::End}) {
            const Vec2 q = pointOf(g, r);
            const double d = distance(p, q);
            if (d > bestD) continue;
            bestD = d;
            const Vec2 t = tangentAt(g, r);
            best = EndPoint{g.id, r, q, r == PointRef::End ? t : t * -1.0};
        }
    }
    return best;
}

Primitive tangentArcFit(Vec2 a, Vec2 dir, const std::vector<Vec2>& pts, Vec2 endNear) {
    // Centre on the normal at a: c = a + n k. A point q on that circle has
    // |q - a|^2 = 2 k (q - a).n; least squares over k.
    const Vec2 d = normalized(dir), n = perp(d);
    double num = 0, den = 0, extent = distance(a, endNear);
    for (Vec2 q : pts) {
        const Vec2 v = q - a;
        const double s = dot(v, n);
        num += dot(v, v) * s;
        den += s * s;
        extent = std::fmax(extent, length(v));
    }
    // Nearly straight (or no bend to measure): a line along dir.
    if (den < 1e-12 || std::fabs(num) < 1e-12 || std::fabs(num / (2.0 * den)) > 40.0 * extent)
        return Primitive::line(a, a + d * dot(endNear - a, d));
    const double k = num / (2.0 * den);
    return arcFrom(a, d, a + n * k, endNear);
}

Primitive tangentArcThrough(Vec2 a, Vec2 dir, Vec2 b) {
    const Vec2 d = normalized(dir), n = perp(d), v = b - a;
    const double s = dot(v, n);
    if (std::fabs(s) < 1e-9 * std::fmax(1.0, length(v))) return Primitive::line(a, b);
    const double k = dot(v, v) / (2.0 * s);
    Primitive p = arcFrom(a, d, a + n * k, b);
    p.b = b;  // exactly
    return p;
}

std::optional<Continuation> continueStroke(const std::vector<Primitive>& geometry, const Stroke& stroke,
                                           const std::function<PrimitiveId()>& newId,
                                           const ContinueOptions& opts, const FitOptions& fit) {
    if (stroke.points.size() < 2) return std::nullopt;
    const std::optional<EndPoint> startEnd = nearestEnd(geometry, stroke.points.front().pos, opts.snapMm);
    std::optional<EndPoint> endEnd = nearestEnd(geometry, stroke.points.back().pos, opts.snapMm);
    if (startEnd && endEnd && startEnd->id == endEnd->id && startEnd->ref == endEnd->ref) endEnd.reset();
    if (!startEnd && !endEnd) return std::nullopt;

    StrokeFit f = fitStroke(stroke, fit);
    if (f.primitives.empty()) return std::nullopt;
    if (f.closed) endEnd.reset();  // a closed loop ends on itself

    Continuation out;
    std::vector<Primitive>& ps = out.primitives;
    ps = f.primitives;
    for (auto& p : ps) p.id = newId();
    const bool single = ps.size() == 1;

    auto findGeom = [&](PrimitiveId id) -> const Primitive* {
        for (const auto& g : geometry)
            if (g.id == id) return &g;
        return nullptr;
    };

    // ---- Start ----
    if (startEnd && ps.front().hasEnds()) {
        Primitive& p0 = ps.front();
        const PrimitiveId firstId = p0.id;
        const Primitive* other = findGeom(startEnd->id);
        const Vec2 a = startEnd->pos, dir = startEnd->out;
        const double turn = angleBetweenDeg(dir, tangentAt(p0, PointRef::Start));
        const bool bothLines = isLine(p0) && other && isLine(*other);
        const bool pinEnd = single && endEnd.has_value();
        JoinKind kind = JoinKind::Corner;
        if (bothLines && turn <= opts.extendAngleDeg) kind = JoinKind::Collinear;
        else if (!bothLines && turn <= opts.tangentAngleDeg) kind = JoinKind::Tangent;

        if (kind == JoinKind::Collinear) {
            const Vec2 b = pinEnd ? endEnd->pos : p0.b;
            const double along = dot(b - a, dir);
            // Pinned to an end off the line: can't be both; make it a corner.
            if (along <= 0 || (pinEnd && distancePointSegment(b, a, a + dir * along) > 1e-6 * along + 1e-9)) {
                kind = JoinKind::Corner;
            } else {
                p0 = Primitive::line(a, a + dir * along);
            }
        } else if (kind == JoinKind::Tangent) {
            Primitive t;
            if (pinEnd) {
                t = tangentArcThrough(a, dir, endEnd->pos);
            } else if (isLine(p0)) {
                t = Primitive::line(a, a + dir * std::fmax(dot(p0.b - a, dir), 1e-6));  // straight off an arc
            } else {
                std::vector<Vec2> pts;
                for (int i = 0; i <= 16; ++i) pts.push_back(pointAt(p0, i / 16.0));
                t = tangentArcFit(a, dir, pts, p0.b);
            }
            t.id = p0.id;
            p0 = t;
        }
        if (kind == JoinKind::Corner) p0 = withEndAt(p0, PointRef::Start, a);
        p0.id = firstId;

        out.constraints.push_back(make(ConstraintType::Coincident, startEnd->id, startEnd->ref, p0.id, PointRef::Start));
        if (kind == JoinKind::Collinear)
            out.constraints.push_back(make(ConstraintType::Parallel, startEnd->id, PointRef::Start, p0.id, PointRef::Start));
        if (kind == JoinKind::Tangent)
            out.constraints.push_back(make(ConstraintType::Tangent, startEnd->id, startEnd->ref, p0.id, PointRef::Start));
        out.startJoin = kind;
        // The next piece starts where this one now ends.
        if (ps.size() > 1) ps[1] = withEndAt(ps[1], PointRef::Start, p0.b);
    }

    // ---- End ----
    if (endEnd && ps.back().hasEnds()) {
        Primitive& pn = ps.back();
        const PrimitiveId lastId = pn.id;
        const Primitive* other = findGeom(endEnd->id);
        const Vec2 e = endEnd->pos, back = endEnd->out;  // back: from the end out towards the stroke
        // Arriving smoothly (along -back) into a line or arc end: make it tangent.
        // A single piece already held tangent at its start can't be at both ends.
        const bool startHeld = single && out.startJoin == JoinKind::Tangent;
        const bool bothLines = isLine(pn) && other && isLine(*other);
        const double turn = angleBetweenDeg(tangentAt(pn, PointRef::End), back * -1.0);
        bool tangent = false;
        if (!startHeld && !bothLines && turn <= opts.tangentAngleDeg && !(single && out.startJoin && isLine(pn))) {
            if (isLine(pn)) {
                // Straight into an arc's end along its direction: swing the line's start.
                const Vec2 a2 = e + back * distance(pn.a, e);
                pn = Primitive::line(a2, e);
            } else {
                // The arc that leaves the end backwards and reaches this piece's start, reversed.
                Primitive r = tangentArcThrough(e, back, pn.a);
                Primitive f2 = r;
                f2.a = r.b;
                f2.b = r.a;
                f2.ccw = !r.ccw;
                pn = f2;
            }
            pn.id = lastId;
            tangent = true;
        }
        if (distance(pn.b, e) > 1e-9) pn = withEndAt(pn, PointRef::End, e);
        if (tangent && ps.size() > 1) {
            Primitive& prev = ps[ps.size() - 2];
            prev = withEndAt(prev, PointRef::End, pn.a);
        }
        if (tangent)
            out.constraints.push_back(make(ConstraintType::Tangent, pn.id, PointRef::End, endEnd->id, endEnd->ref));
        out.endTangent = tangent;
        if (ps.size() > 1) {
            // Keep the chain joined if moving the end changed the start (arcs keep shape).
            Primitive& prev = ps[ps.size() - 2];
            if (distance(prev.b, pn.a) > 1e-9) prev = withEndAt(prev, PointRef::End, pn.a);
        }
        out.constraints.push_back(make(ConstraintType::Coincident, pn.id, PointRef::End, endEnd->id, endEnd->ref));
        out.endJoined = true;
    }

    // Joins inside the stroke.
    for (std::size_t k = 1; k < ps.size(); ++k)
        out.constraints.push_back(make(ConstraintType::Coincident, ps[k - 1].id, PointRef::End, ps[k].id, PointRef::Start));
    if (f.closed && ps.size() >= 2)
        out.constraints.push_back(make(ConstraintType::Coincident, ps.back().id, PointRef::End, ps.front().id, PointRef::Start));
    return out;
}

}  // namespace pensketch
