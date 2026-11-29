// Changing what a piece is (line, arc, circle, spline, none) and turning a
// chain of pieces into one spline. See edit.h.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "pensketch/edit.h"
#include "pensketch/fitting.h"
#include "pensketch/spline.h"

namespace pensketch {

namespace {

Primitive* findPrim(std::vector<Primitive>& g, PrimitiveId id) {
    for (auto& p : g)
        if (p.id == id) return &p;
    return nullptr;
}

Primitive keepIdentity(const Primitive& who, Primitive shape) {
    shape.id = who.id;
    shape.source = who.source;
    shape.alsoFrom = who.alsoFrom;
    shape.construction = who.construction;
    return shape;
}

// The ink points within maxDist of `path`, ordered along it.
std::vector<Vec2> orderedInk(const std::vector<Vec2>& path, const std::vector<Vec2>& ink, double maxDist) {
    std::vector<double> at(path.size(), 0.0);
    for (std::size_t i = 1; i < path.size(); ++i) at[i] = at[i - 1] + distance(path[i - 1], path[i]);
    std::vector<std::pair<double, Vec2>> keyed;
    for (Vec2 q : ink) {
        double best = maxDist, key = -1;
        for (std::size_t i = 0; i + 1 < path.size(); ++i) {
            double t = 0;
            const Vec2 c = closestPointOnSegment(q, path[i], path[i + 1], &t);
            const double d = distance(q, c);
            if (d <= best) {
                best = d;
                key = at[i] + t * (at[i + 1] - at[i]);
            }
        }
        if (key >= 0) keyed.push_back({key, q});
    }
    std::stable_sort(keyed.begin(), keyed.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    std::vector<Vec2> out;
    for (const auto& k : keyed) out.push_back(k.second);
    return out;
}

// Points to fit a spline to: the ink beside the path if there is enough of
// it, else the path itself.
std::vector<Vec2> fitPoints(const std::vector<Vec2>& path, const std::vector<Vec2>& ink, double len) {
    std::vector<Vec2> pts = orderedInk(path, ink, std::max(2.0, 0.15 * len));
    if (pts.size() >= 12) return pts;
    pts.clear();
    std::vector<double> at(path.size(), 0.0);
    for (std::size_t i = 1; i < path.size(); ++i) at[i] = at[i - 1] + distance(path[i - 1], path[i]);
    const int n = 60;
    std::size_t seg = 0;
    for (int k = 0; k <= n; ++k) {
        const double s = at.back() * k / n;
        while (seg + 2 < path.size() && at[seg + 1] < s) ++seg;
        const double span = at[seg + 1] - at[seg];
        pts.push_back(lerp(path[seg], path[seg + 1], span > 0 ? (s - at[seg]) / span : 0.0));
    }
    return pts;
}

bool tangentJoinAt(const std::vector<Constraint>& cons, PrimitiveId id, PointRef r) {
    for (const auto& c : cons)
        if (c.type == ConstraintType::Tangent && ((c.p1 == id && c.r1 == r) || (c.p2 == id && c.r2 == r))) return true;
    return false;
}

// An arc between a and b bowed to follow the ink, or a gentle bow.
std::optional<Primitive> arcBetween(Vec2 a, Vec2 b, const std::vector<Vec2>& ink) {
    const double len = distance(a, b);
    if (len < 1e-9) return std::nullopt;
    const Vec2 m = (a + b) * 0.5, nrm = perp(normalized(b - a));
    double side = 0;
    std::vector<Vec2> pts;
    for (Vec2 q : ink) {
        double t = 0;
        closestPointOnSegment(q, a, b, &t);
        if (t < 0.1 || t > 0.9 || distancePointSegment(q, a, b) > std::max(2.0, 0.6 * len)) continue;
        pts.push_back(q);
        side += dot(q - m, nrm);
    }
    const double meanOff = pts.empty() ? 0.0 : side / static_cast<double>(pts.size());
    Vec2 mid = m + nrm * (0.15 * len * (meanOff < 0 ? -1.0 : 1.0));
    if (pts.size() >= 4 && std::fabs(meanOff) > 0.02 * len) {
        double num = 0, den = 0;
        for (Vec2 q : pts) {
            const double w = 2.0 * dot(a - q, nrm);
            const double rhs = dot(a, a) - dot(q, q) - 2.0 * dot(a - q, m);
            num += w * rhs;
            den += w * w;
        }
        if (den > 1e-12 && std::fabs(num / den) < 50.0 * len) {
            const Vec2 c = m + nrm * (num / den);
            const double r = distance(a, c);
            const Vec2 toMid = distance(m, c) > 1e-9 ? normalized(m - c) : nrm;
            mid = c + toMid * r;
            if ((dot(mid - m, nrm) > 0) != (meanOff > 0)) mid = c - toMid * r;
        }
    }
    const Primitive arc = Primitive::arcThrough(a, mid, b);
    if (arc.kind != PrimitiveKind::Arc) return std::nullopt;
    return arc;
}

bool usesPointRefs(ConstraintType t) { return t == ConstraintType::Coincident || t == ConstraintType::Tangent; }

}  // namespace

const char* shapeName(ShapeKind k) {
    switch (k) {
        case ShapeKind::Line: return "Line";
        case ShapeKind::Arc: return "Arc";
        case ShapeKind::Circle: return "Circle";
        case ShapeKind::Spline: return "Spline";
        case ShapeKind::None: return "None";
    }
    return "";
}

ShapeKind shapeOf(const Primitive& p) {
    switch (p.kind) {
        case PrimitiveKind::Line: return ShapeKind::Line;
        case PrimitiveKind::Arc: return ShapeKind::Arc;
        case PrimitiveKind::Circle: return ShapeKind::Circle;
        case PrimitiveKind::Spline: return ShapeKind::Spline;
    }
    return ShapeKind::None;
}

std::vector<ShapeKind> shapeOptions(const Primitive& p) {
    if (p.hasEnds()) return {ShapeKind::Line, ShapeKind::Arc, ShapeKind::Spline, ShapeKind::None};
    return {ShapeKind::Circle, ShapeKind::Spline, ShapeKind::None};
}

ShapeKind nextShape(const Primitive& p) {
    const auto opts = shapeOptions(p);
    const auto it = std::find(opts.begin(), opts.end(), shapeOf(p));
    if (it == opts.end() || it + 1 == opts.end()) return opts.front();
    return *(it + 1);
}

bool setShape(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints, PrimitiveId id, ShapeKind kind,
              const std::vector<Vec2>& ink, double tolMm) {
    Primitive* p = findPrim(geometry, id);
    if (!p) return false;
    if (kind == ShapeKind::None) return removePrimitive(geometry, constraints, id);
    const auto opts = shapeOptions(*p);
    if (std::find(opts.begin(), opts.end(), kind) == opts.end()) return false;

    const double len = std::max(length(*p), 1e-6);
    const std::vector<Vec2> path = toPolyline(*p, len / 100.0);
    Primitive n;
    switch (kind) {
        case ShapeKind::Line:
            n = Primitive::line(p->a, p->b);
            break;
        case ShapeKind::Arc: {
            const auto arc = arcBetween(p->a, p->b, ink.empty() ? path : ink);
            if (!arc) return false;
            n = *arc;
            break;
        }
        case ShapeKind::Circle: {
            const CircleFit cf = fitCircle(fitPoints(path, ink, len));
            if (!cf.ok) return false;
            n = Primitive::circle(cf.centre, cf.radius);
            break;
        }
        case ShapeKind::Spline: {
            SplineFitOptions so;
            so.tolMm = tolMm;
            so.closed = !p->hasEnds();
            if (!so.closed) {
                so.start = p->a;
                so.end = p->b;
                if (tangentJoinAt(constraints, id, PointRef::Start)) so.startDir = tangentAt(*p, PointRef::Start);
                if (tangentJoinAt(constraints, id, PointRef::End)) so.endDir = tangentAt(*p, PointRef::End);
            }
            std::vector<Vec2> pts = fitPoints(path, ink, len);
            if (so.closed && !pts.empty() && distance(pts.front(), pts.back()) < 1e-9) pts.pop_back();
            const SplineFit f = fitSpline(pts, so);
            if (f.ctrl.size() < 4) return false;
            n = Primitive::spline(f.ctrl, so.closed);
            break;
        }
        case ShapeKind::None:
            break;
    }
    const bool nowLine = n.kind == PrimitiveKind::Line;
    *p = keepIdentity(*p, n);
    // Joins stay; a tangent join stays unless it would join two lines; the rest go.
    constraints.erase(std::remove_if(constraints.begin(), constraints.end(),
                                     [&](const Constraint& c) {
                                         if (!c.involves(id)) return false;
                                         if (c.type == ConstraintType::Coincident) return false;
                                         if (c.type != ConstraintType::Tangent) return true;
                                         const PrimitiveId other = c.p1 == id ? c.p2 : c.p1;
                                         const Primitive* o = findPrim(geometry, other);
                                         return !o || (nowLine && o->kind == PrimitiveKind::Line) ||
                                                !p->hasEnds();
                                     }),
                      constraints.end());
    return true;
}

namespace {

struct ChainLink {
    PrimitiveId id;
    bool reversed;  // walk it from b to a
};

// Orders the pieces into one chain. Empty if they don't form one.
std::vector<ChainLink> orderChain(const std::vector<Primitive>& g, const std::vector<Constraint>& cons,
                                  const std::vector<PrimitiveId>& ids, bool& closed) {
    closed = false;
    std::set<PrimitiveId> in(ids.begin(), ids.end());
    if (in.size() < 2) return {};
    for (PrimitiveId id : in) {
        const Primitive* p = nullptr;
        for (const auto& q : g)
            if (q.id == id) p = &q;
        if (!p || !p->hasEnds()) return {};
    }
    // (id, end) -> (id, end) for joins inside the set.
    std::map<std::pair<PrimitiveId, int>, std::pair<PrimitiveId, int>> link;
    for (const auto& c : cons) {
        if (c.type != ConstraintType::Coincident || !c.p2 || !in.count(c.p1) || !in.count(c.p2) || c.p1 == c.p2) continue;
        if (c.r1 == PointRef::Centre || c.r2 == PointRef::Centre) continue;
        const auto a = std::make_pair(c.p1, c.r1 == PointRef::End ? 1 : 0);
        const auto b = std::make_pair(c.p2, c.r2 == PointRef::End ? 1 : 0);
        if (link.count(a) || link.count(b)) return {};  // a branch
        link[a] = b;
        link[b] = a;
    }
    // Start at a piece with a free end (or anywhere, for a loop).
    std::pair<PrimitiveId, int> startEnd{*in.begin(), 0};
    for (PrimitiveId id : in)
        for (int e = 0; e < 2; ++e)
            if (!link.count({id, e})) {
                startEnd = {id, e};
                goto found;
            }
found:
    std::vector<ChainLink> out;
    std::set<PrimitiveId> seen;
    std::pair<PrimitiveId, int> cur = startEnd;  // entering this piece at this end
    while (true) {
        if (seen.count(cur.first)) break;
        seen.insert(cur.first);
        out.push_back({cur.first, cur.second == 1});
        const std::pair<PrimitiveId, int> exitEnd{cur.first, 1 - cur.second};
        const auto it = link.find(exitEnd);
        if (it == link.end()) break;
        cur = it->second;
    }
    if (seen.size() != in.size()) return {};
    const std::pair<PrimitiveId, int> lastExit{out.back().id, out.back().reversed ? 0 : 1};
    const auto it = link.find(lastExit);
    closed = it != link.end() && it->second.first == out.front().id;
    return out;
}

}  // namespace

bool isChain(const std::vector<Primitive>& geometry, const std::vector<Constraint>& constraints,
             const std::vector<PrimitiveId>& ids) {
    bool closed = false;
    return !orderChain(geometry, constraints, ids, closed).empty();
}

std::optional<PrimitiveId> chainToSpline(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints,
                                         const std::vector<PrimitiveId>& ids, const std::vector<Vec2>& ink,
                                         double tolMm) {
    bool closed = false;
    const std::vector<ChainLink> chain = orderChain(geometry, constraints, ids, closed);
    if (chain.empty()) return std::nullopt;
    std::set<PrimitiveId> in;
    for (const auto& l : chain) in.insert(l.id);

    // The chain as one path, start to end.
    std::vector<Vec2> path;
    double len = 0;
    for (const auto& l : chain) {
        const Primitive& p = *findPrim(geometry, l.id);
        std::vector<Vec2> poly = toPolyline(p, std::max(length(p) / 60.0, 1e-3));
        if (l.reversed) std::reverse(poly.begin(), poly.end());
        if (!path.empty()) poly.erase(poly.begin());
        path.insert(path.end(), poly.begin(), poly.end());
        len += length(p);
    }
    const Primitive& first = *findPrim(geometry, chain.front().id);
    const Primitive& last = *findPrim(geometry, chain.back().id);
    const PointRef firstStart = chain.front().reversed ? PointRef::End : PointRef::Start;
    const PointRef lastEnd = chain.back().reversed ? PointRef::Start : PointRef::End;

    SplineFitOptions so;
    so.tolMm = tolMm;
    so.closed = closed;
    so.maxCtrl = std::max(12, static_cast<int>(chain.size()) * 3);
    if (!closed) {
        so.start = pointOf(first, firstStart);
        so.end = pointOf(last, lastEnd);
        // Held tangent where the chain met the rest smoothly.
        auto outsideTangent = [&](PrimitiveId id, PointRef r) {
            for (const auto& c : constraints)
                if (c.type == ConstraintType::Tangent && ((c.p1 == id && c.r1 == r && !in.count(c.p2)) ||
                                                          (c.p2 == id && c.r2 == r && !in.count(c.p1))))
                    return true;
            return false;
        };
        if (outsideTangent(first.id, firstStart)) {
            const Vec2 t = tangentAt(first, firstStart);
            so.startDir = chain.front().reversed ? t * -1.0 : t;
        }
        if (outsideTangent(last.id, lastEnd)) {
            const Vec2 t = tangentAt(last, lastEnd);
            so.endDir = chain.back().reversed ? t * -1.0 : t;
        }
    }
    std::vector<Vec2> pts = fitPoints(path, ink, len);
    if (closed && pts.size() > 2 && distance(pts.front(), pts.back()) < 1e-9) pts.pop_back();
    const SplineFit f = fitSpline(pts, so);
    if (f.ctrl.size() < 4) return std::nullopt;

    Primitive s = keepIdentity(first, Primitive::spline(f.ctrl, closed));
    for (const auto& l : chain) {
        const Primitive& p = *findPrim(geometry, l.id);
        for (StrokeId src : std::vector<StrokeId>{p.source})
            if (src && src != s.source && std::find(s.alsoFrom.begin(), s.alsoFrom.end(), src) == s.alsoFrom.end())
                s.alsoFrom.push_back(src);
        for (StrokeId src : p.alsoFrom)
            if (src && src != s.source && std::find(s.alsoFrom.begin(), s.alsoFrom.end(), src) == s.alsoFrom.end())
                s.alsoFrom.push_back(src);
    }

    // Constraints: inside the chain they go; joins and tangents at the
    // chain's two outer ends move to the spline's start and end; whole-piece
    // ones (horizontal, equal, ...) go.
    std::vector<Constraint> out;
    for (Constraint c : constraints) {
        const bool on1 = in.count(c.p1) != 0, on2 = c.p2 && in.count(c.p2) != 0;
        if (!on1 && !on2) {
            out.push_back(c);
            continue;
        }
        if ((on1 && on2) || !usesPointRefs(c.type) || closed) continue;
        PrimitiveId& pid = on1 ? c.p1 : c.p2;
        PointRef& ref = on1 ? c.r1 : c.r2;
        if (pid == first.id && ref == firstStart) ref = PointRef::Start;
        else if (pid == last.id && ref == lastEnd) ref = PointRef::End;
        else continue;
        pid = s.id;
        out.push_back(c);
    }
    std::vector<Primitive> g;
    for (const auto& p : geometry) {
        if (p.id == s.id) g.push_back(s);
        else if (!in.count(p.id)) g.push_back(p);
    }
    geometry = std::move(g);
    constraints = std::move(out);
    return s.id;
}

}  // namespace pensketch
