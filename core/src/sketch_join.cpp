#include "pensketch/sketch_join.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

namespace {

constexpr double kDeg = kPi / 180.0;

bool held(const std::vector<Constraint>& cons, PrimitiveId id, PointRef r) {
    for (const auto& c : cons) {
        if (c.type != ConstraintType::Coincident) continue;
        if ((c.p1 == id && c.r1 == r) || (c.p2 == id && c.r2 == r)) return true;
    }
    return false;
}

// Replaces the shape of a primitive, keeping who it is (id, source stroke).
void reshape(Primitive& p, Primitive shape) {
    shape.id = p.id;
    shape.source = p.source;
    shape.construction = p.construction;
    p = shape;
}

void setEnd(Primitive& p, PointRef r, Vec2 v) {
    if (p.kind == PrimitiveKind::Line) {
        (r == PointRef::Start ? p.a : p.b) = v;
    } else if (p.kind == PrimitiveKind::Arc) {
        const Vec2 mid = pointAt(p, 0.5);
        reshape(p, r == PointRef::Start ? Primitive::arcThrough(v, mid, p.b) : Primitive::arcThrough(p.a, mid, v));
    }
}

PointRef other(PointRef r) { return r == PointRef::Start ? PointRef::End : PointRef::Start; }

// Where segments a0-a1 and b0-b1 cross; t and u are the positions along each (0..1).
bool crossing(Vec2 a0, Vec2 a1, Vec2 b0, Vec2 b1, Vec2& x, double& t, double& u) {
    const Vec2 r = a1 - a0, s = b1 - b0;
    const double den = cross(r, s);
    if (std::fabs(den) < 1e-12) return false;
    t = cross(b0 - a0, s) / den;
    u = cross(b0 - a0, r) / den;
    if (t < 0 || t > 1 || u < 0 || u > 1) return false;
    x = a0 + r * t;
    return true;
}

bool infiniteIntersection(const Primitive& p, const Primitive& q, Vec2& x) {
    const Vec2 d1 = p.b - p.a, d2 = q.b - q.a;
    const double den = cross(d1, d2);
    if (std::fabs(den) < 1e-12) return false;
    x = p.a + d1 * (cross(q.a - p.a, d2) / den);
    return true;
}

Constraint coincident(PrimitiveId p1, PointRef r1, PrimitiveId p2, PointRef r2) {
    Constraint c;
    c.type = ConstraintType::Coincident;
    c.p1 = p1; c.r1 = r1; c.p2 = p2; c.r2 = r2;
    return c;
}

// A line drawn across the corner where lines A and B meet, sticking out a
// little past both: the corner is cut back to the line (a chamfer).
int cutCorners(std::vector<Primitive>& g, std::vector<Constraint>& cons, const std::set<PrimitiveId>& movable,
               const JoinOptions& o) {
    int made = 0;
    for (std::size_t l = 0; l < g.size(); ++l) {
        if (g[l].kind != PrimitiveKind::Line || !movable.count(g[l].id)) continue;
        if (held(cons, g[l].id, PointRef::Start) || held(cons, g[l].id, PointRef::End)) continue;
        for (std::size_t ci = 0; ci < cons.size(); ++ci) {
            const Constraint c = cons[ci];
            if (c.type != ConstraintType::Coincident || c.p1 == g[l].id || c.p2 == g[l].id) continue;
            if (c.r1 == PointRef::Centre || c.r2 == PointRef::Centre) continue;
            auto find = [&](PrimitiveId id) {
                for (std::size_t k = 0; k < g.size(); ++k)
                    if (g[k].id == id) return k;
                return g.size();
            };
            const std::size_t ia = find(c.p1), ib = find(c.p2);
            if (ia == g.size() || ib == g.size()) continue;
            Primitive &A = g[ia], &B = g[ib], &L = g[l];
            if (A.kind != PrimitiveKind::Line || B.kind != PrimitiveKind::Line) continue;
            if (!movable.count(A.id) || !movable.count(B.id)) continue;
            const Vec2 J = pointOf(A, c.r1);
            Vec2 pa, pb;
            double ta, ua, tb, ub;
            if (!crossing(L.a, L.b, A.a, A.b, pa, ta, ua) || !crossing(L.a, L.b, B.a, B.b, pb, tb, ub)) continue;
            if (distance(J, pa) > 0.6 * length(A) || distance(J, pb) > 0.6 * length(B)) continue;
            // The line must stick out only a little past the two sides.
            const double lenL = length(L);
            const double lo = std::min(ta, tb), hi = std::max(ta, tb);
            const double slack = std::max(3.0 * o.jitterMm, 0.4 * lenL);
            if (lo * lenL > slack || (1 - hi) * lenL > slack || (hi - lo) * lenL < 3.0 * o.jitterMm) continue;
            setEnd(A, c.r1, pa);
            setEnd(B, c.r2, pb);
            const bool aFirst = ta < tb;
            reshape(L, Primitive::line(aFirst ? pa : pb, aFirst ? pb : pa));
            cons.erase(cons.begin() + static_cast<std::ptrdiff_t>(ci));
            cons.push_back(coincident(A.id, c.r1, L.id, aFirst ? PointRef::Start : PointRef::End));
            cons.push_back(coincident(B.id, c.r2, L.id, aFirst ? PointRef::End : PointRef::Start));
            made += 2;
            break;
        }
    }
    return made;
}

struct Candidate {
    double cost;
    std::size_t p, q;
    PointRef rp, rq;
    Vec2 x;
};

}  // namespace

int joinEnds(std::vector<Primitive>& g, std::vector<Constraint>& cons, const std::set<PrimitiveId>& movable,
             const JoinOptions& o) {
    int made = cutCorners(g, cons, movable, o);

    struct Loose {
        std::size_t prim;
        PointRef ref;
    };
    std::vector<Loose> loose;
    for (std::size_t i = 0; i < g.size(); ++i) {
        if (!g[i].hasEnds()) continue;
        for (PointRef r : {PointRef::Start, PointRef::End})
            if (!held(cons, g[i].id, r)) loose.push_back({i, r});
    }

    // A line end may move to X if X is not too far and keeps the line's direction.
    auto canMove = [&](const Primitive& p, PointRef r, Vec2 x) {
        if (p.kind != PrimitiveKind::Line) return false;
        const Vec2 e = pointOf(p, r), oEnd = pointOf(p, other(r));
        const double len = length(p);
        if (distance(e, x) > std::max(3.0 * o.jitterMm, o.reachFraction * len)) return false;
        return dot(x - oEnd, e - oEnd) > 0 && distance(x, oEnd) >= 0.3 * len;
    };

    std::vector<Candidate> cands;
    const double sinCorner = std::sin(o.minCornerDeg * kDeg);
    for (std::size_t i = 0; i < loose.size(); ++i)
        for (std::size_t j = i + 1; j < loose.size(); ++j) {
            const Loose a = loose[i], b = loose[j];
            if (a.prim == b.prim) continue;
            const Primitive &P = g[a.prim], &Q = g[b.prim];
            const bool mp = movable.count(P.id) > 0, mq = movable.count(Q.id) > 0;
            if (!mp && !mq) continue;
            const Vec2 e = pointOf(P, a.ref), f = pointOf(Q, b.ref);
            bool done = false;
            if (P.kind == PrimitiveKind::Line && Q.kind == PrimitiveKind::Line &&
                std::fabs(cross(normalized(P.b - P.a), normalized(Q.b - Q.a))) > sinCorner) {
                Vec2 x;
                if (infiniteIntersection(P, Q, x)) {
                    const bool okP = mp ? canMove(P, a.ref, x) : distance(e, x) <= 3.0 * o.jitterMm;
                    const bool okQ = mq ? canMove(Q, b.ref, x) : distance(f, x) <= 3.0 * o.jitterMm;
                    if (okP && okQ) {
                        if (!mp) x = e;
                        if (!mq) x = f;
                        cands.push_back({distance(e, x) + distance(f, x), a.prim, b.prim, a.ref, b.ref, x});
                        done = true;
                    }
                }
            }
            if (done) continue;
            const double gap = std::max(3.0 * o.jitterMm, o.gapFraction * std::min(length(P), length(Q)));
            const double d = distance(e, f);
            if (d > gap) continue;
            if (P.kind == PrimitiveKind::Line && Q.kind == PrimitiveKind::Line) {
                // Nearly parallel lines join only end to end, as one line
                // carried on: not two lines lying side by side.
                const Vec2 dir = normalized(P.b - P.a);
                if (std::fabs(cross(dir, f - e)) > std::max(3.0 * o.jitterMm, 0.25 * d)) continue;
                const Vec2 outP = normalized(e - pointOf(P, other(a.ref))), outQ = normalized(f - pointOf(Q, other(b.ref)));
                if (dot(outP, outQ) > -0.5) continue;  // must point at each other
            }
            const Vec2 x = !mp ? e : !mq ? f : (e + f) * 0.5;
            cands.push_back({d, a.prim, b.prim, a.ref, b.ref, x});
        }
    std::sort(cands.begin(), cands.end(), [](const Candidate& l, const Candidate& r) { return l.cost < r.cost; });

    std::vector<std::pair<std::size_t, PointRef>> used;
    auto isUsed = [&](std::size_t p, PointRef r) {
        return std::find(used.begin(), used.end(), std::make_pair(p, r)) != used.end();
    };
    std::vector<std::pair<std::size_t, std::size_t>> pairs;  // primitives already joined once
    for (const auto& c : cons) {
        if (c.type != ConstraintType::Coincident) continue;
        std::size_t i1 = g.size(), i2 = g.size();
        for (std::size_t k = 0; k < g.size(); ++k) {
            if (g[k].id == c.p1) i1 = k;
            if (g[k].id == c.p2) i2 = k;
        }
        if (i1 < g.size() && i2 < g.size()) pairs.push_back({std::min(i1, i2), std::max(i1, i2)});
    }
    for (const auto& c : cands) {
        if (isUsed(c.p, c.rp) || isUsed(c.q, c.rq)) continue;
        const auto pq = std::make_pair(std::min(c.p, c.q), std::max(c.p, c.q));
        if (std::find(pairs.begin(), pairs.end(), pq) != pairs.end()) continue;  // no two-sided shapes
        pairs.push_back(pq);
        used.push_back({c.p, c.rp});
        used.push_back({c.q, c.rq});
        if (movable.count(g[c.p].id)) setEnd(g[c.p], c.rp, c.x);
        if (movable.count(g[c.q].id)) setEnd(g[c.q], c.rq, c.x);
        cons.push_back(coincident(g[c.p].id, c.rp, g[c.q].id, c.rq));
        ++made;
    }
    return made;
}

}  // namespace pensketch
