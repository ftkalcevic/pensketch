#include "pensketch/constraints.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>

namespace pensketch {

namespace {

constexpr double kDeg = kPi / 180.0;

const Primitive* findPrim(const std::vector<Primitive>& g, PrimitiveId id) {
    for (const auto& p : g)
        if (p.id == id) return &p;
    return nullptr;
}

bool isLine(const Primitive* p) { return p && p->kind == PrimitiveKind::Line; }
bool isRound(const Primitive* p) { return p && p->isRound(); }
bool isSpline(const Primitive* p) { return p && p->kind == PrimitiveKind::Spline; }

struct NameEntry {
    ConstraintType type;
    const char* name;
    const char* symbol;
};

const NameEntry kNames[] = {
    {ConstraintType::Coincident, "coincident", "\xE2\x97\x8F"},      // ●
    {ConstraintType::Horizontal, "horizontal", "H"},
    {ConstraintType::Vertical, "vertical", "V"},
    {ConstraintType::Parallel, "parallel", "\xE2\x88\xA5"},          // ∥
    {ConstraintType::Perpendicular, "perpendicular", "\xE2\x8A\xA5"},  // ⊥
    {ConstraintType::Tangent, "tangent", "T"},
    {ConstraintType::Concentric, "concentric", "\xE2\x97\x8E"},      // ◎
    {ConstraintType::EqualLength, "equalLength", "="},
    {ConstraintType::EqualRadius, "equalRadius", "=R"},
    {ConstraintType::Distance, "distance", "\xE2\x86\x94"},  // ↔
    {ConstraintType::Radius, "radius", "R"},
    {ConstraintType::PairDistance, "pairDistance", "\xE2\x86\x94"},
    {ConstraintType::Angle, "angle", "\xE2\x88\xA0"},  // ∠
    {ConstraintType::Symmetric, "symmetric", "\xE2\x87\x94"},  // ⇔
};

// ---- Error terms ---------------------------------------------------------

// Appends the residuals for one constraint (mm). Returns false if the
// constraint refers to missing or wrong-kind primitives.
bool residuals(const std::vector<Primitive>& g, const Constraint& c, std::vector<double>& out) {
    const Primitive* a = findPrim(g, c.p1);
    const Primitive* b = c.p2 ? findPrim(g, c.p2) : nullptr;
    if (!a) return false;
    auto lineScale = [](const Primitive* p, const Primitive* q) {
        return 0.5 * (length(*p) + length(*q));
    };
    switch (c.type) {
        case ConstraintType::Horizontal:
            if (!isLine(a)) return false;
            out.push_back(a->b.y - a->a.y);
            return true;
        case ConstraintType::Vertical:
            if (!isLine(a)) return false;
            out.push_back(a->b.x - a->a.x);
            return true;
        case ConstraintType::Parallel:
        case ConstraintType::Perpendicular: {
            if (!isLine(a) || !isLine(b)) return false;
            const Vec2 d1 = a->b - a->a, d2 = b->b - b->a;
            const double l1 = length(d1), l2 = length(d2);
            if (l1 < 1e-12 || l2 < 1e-12) { out.push_back(0); return true; }
            const double v = c.type == ConstraintType::Parallel ? cross(d1, d2) : dot(d1, d2);
            out.push_back(v / (l1 * l2) * lineScale(a, b));
            return true;
        }
        case ConstraintType::Coincident: {
            if (!b) return false;
            const Vec2 d = pointOf(*a, c.r1) - pointOf(*b, c.r2);
            out.push_back(d.x);
            out.push_back(d.y);
            return true;
        }
        case ConstraintType::Concentric: {
            if (!isRound(a) || !isRound(b)) return false;
            out.push_back(a->centre.x - b->centre.x);
            out.push_back(a->centre.y - b->centre.y);
            return true;
        }
        case ConstraintType::EqualLength:
            if (!isLine(a) || !isLine(b)) return false;
            out.push_back(length(*a) - length(*b));
            return true;
        case ConstraintType::EqualRadius:
            if (!isRound(a) || !isRound(b)) return false;
            out.push_back(a->radius - b->radius);
            return true;
        case ConstraintType::Distance:
            if (!isLine(a) || c.driven) return false;  // a driven dimension only reports
            out.push_back(length(*a) - c.value);
            return true;
        case ConstraintType::Radius:
            if (!isRound(a) || c.driven) return false;
            out.push_back(a->radius - c.value);
            return true;
        case ConstraintType::PairDistance:
            if (!b || c.driven || isSpline(a) || isSpline(b)) return false;
            out.push_back(pairMeasure(*a, *b, c) - c.value);
            return true;
        case ConstraintType::Angle: {
            if (!isLine(a) || !isLine(b) || c.driven) return false;
            const double s = std::min({length(*a), length(*b), 50.0});
            out.push_back((pairMeasure(*a, *b, c) - c.value) * kDeg * s);
            return true;
        }
        case ConstraintType::Tangent: {
            if (!b) return false;
            if (isLine(a) && isLine(b)) return false;
            if (isSpline(a) || isSpline(b)) {
                // Meeting smoothly at the given ends: the directions there line up.
                if (c.r1 == PointRef::Centre || c.r2 == PointRef::Centre || !a->hasEnds() || !b->hasEnds()) return false;
                const double s = std::min({length(*a), length(*b), 50.0});
                out.push_back(cross(tangentAt(*a, c.r1), tangentAt(*b, c.r2)) * s);
                return true;
            }
            if (isRound(a) && isRound(b) && c.r1 == PointRef::Centre && c.r2 == PointRef::Centre) {
                // Two arcs or circles touching: centres the radii apart (added
                // outside, or the difference when one is inside the other).
                const double want = c.axis == 1 ? std::fabs(a->radius - b->radius) : a->radius + b->radius;
                out.push_back(distance(a->centre, b->centre) - want);
                return true;
            }
            if (isLine(a) || isLine(b)) {
                const Primitive* ln = isLine(a) ? a : b;
                const Primitive* rd = isLine(a) ? b : a;
                const PointRef rr = isLine(a) ? c.r2 : c.r1;
                const Vec2 dir = ln->b - ln->a;
                const double l = length(dir);
                if (l < 1e-12) { out.push_back(0); return true; }
                if (!isRound(rd)) return false;
                if (rd->kind == PrimitiveKind::Circle || rr == PointRef::Centre) {
                    // Line touches the circle: distance from centre to the line = radius.
                    const double dist = std::fabs(cross(dir, rd->centre - ln->a)) / l;
                    out.push_back(dist - rd->radius);
                } else {
                    // Line direction perpendicular to the radius at the arc's end.
                    const Vec2 rad = pointOf(*rd, rr) - rd->centre;
                    const double rl = length(rad);
                    out.push_back(rl < 1e-12 ? 0 : dot(dir, rad) / (l * rl) * rd->radius);
                }
                return true;
            }
            // Two round shapes meeting at points r1/r2: centres and contact point collinear.
            const Vec2 p = pointOf(*a, c.r1 == PointRef::Centre ? PointRef::Start : c.r1);
            const Vec2 u = p - a->centre, v = p - b->centre;
            const double lu = length(u), lv = length(v);
            out.push_back(lu < 1e-12 || lv < 1e-12 ? 0 : cross(u, v) / (lu * lv) * std::min(a->radius, b->radius));
            return true;
        }
        case ConstraintType::Symmetric: {
            // The middle of the two points on the line, and the two points
            // square across it.
            const Primitive* ax = c.p3 ? findPrim(g, c.p3) : nullptr;
            if (!b || !ax || !isLine(ax)) return false;
            const Vec2 pa = pointOf(*a, c.r1), pb = pointOf(*b, c.r2);
            const Vec2 d = ax->b - ax->a;
            const double l = length(d);
            if (l < 1e-12) { out.push_back(0); out.push_back(0); return true; }
            const Vec2 u = d / l;
            out.push_back(cross(u, (pa + pb) * 0.5 - ax->a));
            out.push_back(dot(pb - pa, u));
            return true;
        }
    }
    return false;
}

// ---- Variables -----------------------------------------------------------

int varCount(const Primitive& p) {
    switch (p.kind) {
        case PrimitiveKind::Line: return 4;
        case PrimitiveKind::Arc: return 7;
        case PrimitiveKind::Circle: return 3;
        case PrimitiveKind::Spline: return static_cast<int>(2 * p.ctrl.size());
    }
    return 0;
}

void readVars(const Primitive& p, double* v) {
    switch (p.kind) {
        case PrimitiveKind::Line: v[0] = p.a.x; v[1] = p.a.y; v[2] = p.b.x; v[3] = p.b.y; break;
        case PrimitiveKind::Arc:
            v[0] = p.a.x; v[1] = p.a.y; v[2] = p.b.x; v[3] = p.b.y;
            v[4] = p.centre.x; v[5] = p.centre.y; v[6] = p.radius;
            break;
        case PrimitiveKind::Circle: v[0] = p.centre.x; v[1] = p.centre.y; v[2] = p.radius; break;
        case PrimitiveKind::Spline:
            for (std::size_t i = 0; i < p.ctrl.size(); ++i) {
                v[2 * i] = p.ctrl[i].x;
                v[2 * i + 1] = p.ctrl[i].y;
            }
            break;
    }
}

void writeVars(Primitive& p, const double* v) {
    switch (p.kind) {
        case PrimitiveKind::Line: p.a = {v[0], v[1]}; p.b = {v[2], v[3]}; break;
        case PrimitiveKind::Arc:
            p.a = {v[0], v[1]}; p.b = {v[2], v[3]}; p.centre = {v[4], v[5]}; p.radius = v[6];
            break;
        case PrimitiveKind::Circle: p.centre = {v[0], v[1]}; p.radius = v[2]; break;
        case PrimitiveKind::Spline:
            for (std::size_t i = 0; i < p.ctrl.size(); ++i) p.ctrl[i] = {v[2 * i], v[2 * i + 1]};
            p.syncEnds();
            break;
    }
}

// Solves (A) x = b for a dense symmetric positive definite A (Cholesky).
bool choleskySolve(std::vector<double>& A, std::vector<double>& b, std::size_t n) {
    for (std::size_t j = 0; j < n; ++j) {
        double d = A[j * n + j];
        for (std::size_t k = 0; k < j; ++k) d -= A[j * n + k] * A[j * n + k];
        if (!(d > 0)) return false;
        d = std::sqrt(d);
        A[j * n + j] = d;
        for (std::size_t i = j + 1; i < n; ++i) {
            double s = A[i * n + j];
            for (std::size_t k = 0; k < j; ++k) s -= A[i * n + k] * A[j * n + k];
            A[i * n + j] = s / d;
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        double s = b[i];
        for (std::size_t k = 0; k < i; ++k) s -= A[i * n + k] * b[k];
        b[i] = s / A[i * n + i];
    }
    for (std::size_t i = n; i-- > 0;) {
        double s = b[i];
        for (std::size_t k = i + 1; k < n; ++k) s -= A[k * n + i] * b[k];
        b[i] = s / A[i * n + i];
    }
    return true;
}

}  // namespace

const char* constraintName(ConstraintType t) {
    for (const auto& e : kNames)
        if (e.type == t) return e.name;
    return "unknown";
}

bool constraintFromName(const std::string& s, ConstraintType& out) {
    for (const auto& e : kNames)
        if (s == e.name) { out = e.type; return true; }
    return false;
}

const char* constraintSymbol(ConstraintType t) {
    for (const auto& e : kNames)
        if (e.type == t) return e.symbol;
    return "?";
}

bool sameConstraint(const Constraint& a, const Constraint& b) {
    if (a.type != b.type) return false;
    if (a.type == ConstraintType::PairDistance || a.type == ConstraintType::Angle)  // one per pair
        return (a.p1 == b.p1 && a.p2 == b.p2) || (a.p1 == b.p2 && a.p2 == b.p1);
    if (a.type == ConstraintType::Distance || a.type == ConstraintType::Radius) return a.p1 == b.p1;  // one per piece
    if (a.p3 != b.p3) return false;
    if (a.type == ConstraintType::Tangent && a.r1 == PointRef::Centre && a.r2 == PointRef::Centre && a.axis != b.axis)
        return false;
    if (a.p1 == b.p1 && a.p2 == b.p2 && a.r1 == b.r1 && a.r2 == b.r2) return true;
    return a.p1 == b.p2 && a.p2 == b.p1 && a.r1 == b.r2 && a.r2 == b.r1;
}

std::optional<Vec2> lineIntersection(const Primitive& a, const Primitive& b) {
    const Vec2 r = a.b - a.a, s = b.b - b.a;
    const double d = cross(r, s);
    if (std::fabs(d) < 1e-9 * std::max(1.0, length(r) * length(s))) return std::nullopt;
    const double t = cross(b.a - a.a, s) / d;
    return a.a + r * t;
}

Vec2 armDirection(const Primitive& line, Vec2 x) {
    const Vec2 far = distance(line.a, x) > distance(line.b, x) ? line.a : line.b;
    const Vec2 d = far - x;
    return length(d) > 1e-9 ? normalized(d) : normalized(line.b - line.a);
}

double pairMeasure(const Primitive& a, const Primitive& b, const Constraint& con) {
    const bool la = a.kind == PrimitiveKind::Line, lb = b.kind == PrimitiveKind::Line;
    if (con.type == ConstraintType::Angle) {
        if (!la || !lb) return 0;
        const auto x = lineIntersection(a, b);
        double ang = 0;
        if (!x) {
            ang = dot(a.b - a.a, b.b - b.a) >= 0 ? 0.0 : 180.0;
        } else {
            const double c = std::clamp(dot(armDirection(a, *x), armDirection(b, *x)), -1.0, 1.0);
            ang = std::acos(c) / kDeg;
        }
        return con.supplement ? 180.0 - ang : ang;
    }
    auto pointToLine = [](const Primitive& ln, Vec2 p) {
        const Vec2 d = ln.b - ln.a;
        const double l = length(d);
        return l < 1e-12 ? distance(ln.a, p) : std::fabs(cross(d, p - ln.a)) / l;
    };
    // A Whole line is the line itself; anything else is a point (an arc or circle: its centre).
    const bool wa = la && con.r1 == PointRef::Whole, wb = lb && con.r2 == PointRef::Whole;
    const Vec2 pa = pointOf(a, con.r1), pb = pointOf(b, con.r2);
    if (wa && wb) return pointToLine(a, (b.a + b.b) * 0.5);  // parallel lines: how far apart
    if (wa) return pointToLine(a, pb);
    if (wb) return pointToLine(b, pa);
    if (con.axis == 1) return std::fabs(pa.x - pb.x);
    if (con.axis == 2) return std::fabs(pa.y - pb.y);
    return distance(pa, pb);
}

double constraintError(const std::vector<Primitive>& g, const Constraint& c) {
    std::vector<double> r;
    if (!residuals(g, c, r)) return 0.0;
    double s = 0;
    for (double v : r) s += v * v;
    return std::sqrt(s);
}

Vec2 constraintAnchor(const std::vector<Primitive>& g, const Constraint& c) {
    const Primitive* a = findPrim(g, c.p1);
    const Primitive* b = c.p2 ? findPrim(g, c.p2) : nullptr;
    if (!a) return {};
    auto mid = [](const Primitive& p) { return p.kind == PrimitiveKind::Circle ? p.centre + Vec2{p.radius, 0} : pointAt(p, 0.5); };
    switch (c.type) {
        case ConstraintType::Horizontal:
        case ConstraintType::Vertical: return mid(*a);
        case ConstraintType::Coincident: return pointOf(*a, c.r1);
        case ConstraintType::Concentric: return a->centre;
        case ConstraintType::Tangent:
            if (b && (a->kind == PrimitiveKind::Line) != (b->kind == PrimitiveKind::Line) && (a->isRound() || b->isRound()) &&
                (c.r1 == PointRef::Whole || c.r2 == PointRef::Whole || c.r1 == PointRef::Centre || c.r2 == PointRef::Centre)) {
                // A line touching an arc or circle: where it touches.
                const Primitive& ln = a->kind == PrimitiveKind::Line ? *a : *b;
                const Primitive& rd = a->kind == PrimitiveKind::Line ? *b : *a;
                const Vec2 u = normalized(ln.b - ln.a);
                return ln.a + u * dot(rd.centre - ln.a, u);
            }
            if (b && a->isRound() && b->isRound() && c.r1 == PointRef::Centre && c.r2 == PointRef::Centre) {
                const Vec2 d = distance(a->centre, b->centre) > 1e-9 ? normalized(b->centre - a->centre) : Vec2{1, 0};
                return a->centre + d * (c.axis == 1 && a->radius < b->radius ? -a->radius : a->radius);
            }
            if (a->hasEnds() && c.r1 != PointRef::Centre) return pointOf(*a, c.r1);
            return b ? (mid(*a) + mid(*b)) * 0.5 : mid(*a);
        case ConstraintType::Symmetric:
            if (b) return (pointOf(*a, c.r1) + pointOf(*b, c.r2)) * 0.5;  // on the line, between them
            return mid(*a);
        case ConstraintType::Perpendicular:
            if (b) {
                // At the corner if the lines meet, else between their midpoints.
                for (PointRef r1 : {PointRef::Start, PointRef::End})
                    for (PointRef r2 : {PointRef::Start, PointRef::End})
                        if (distance(pointOf(*a, r1), pointOf(*b, r2)) < 1e-6) return pointOf(*a, r1);
            }
            [[fallthrough]];
        default: return b ? (mid(*a) + mid(*b)) * 0.5 : mid(*a);
    }
}

std::vector<Constraint> inferConstraints(const std::vector<Primitive>& g,
                                         const std::vector<Constraint>& existing,
                                         const std::vector<PrimitiveId>& focusIds,
                                         const InferOptions& o) {
    std::set<PrimitiveId> focus(focusIds.begin(), focusIds.end());
    auto inFocus = [&](const Primitive& p) { return focus.empty() || focus.count(p.id) > 0; };
    std::vector<Constraint> out;
    auto have = [&](const Constraint& c) {
        for (const auto& e : existing)
            if (sameConstraint(e, c)) return true;
        for (const auto& e : out)
            if (sameConstraint(e, c)) return true;
        return false;
    };
    auto add = [&](Constraint c) {
        if (!have(c)) out.push_back(c);
    };
    auto hasType = [&](ConstraintType t, PrimitiveId p) {
        for (const std::vector<Constraint>* list : {&existing, static_cast<const std::vector<Constraint>*>(&out)})
            for (const auto& e : *list)
                if (e.type == t && e.p1 == p) return true;
        return false;
    };
    auto coincidentPair = [&](PrimitiveId p, PointRef rp, PrimitiveId q, PointRef rq) {
        Constraint c;
        c.type = ConstraintType::Coincident;
        c.p1 = p; c.r1 = rp; c.p2 = q; c.r2 = rq;
        for (const std::vector<Constraint>* list : {&existing, static_cast<const std::vector<Constraint>*>(&out)})
            for (const auto& e : *list)
                if (sameConstraint(e, c)) return true;
        return false;
    };

    const double sinTol = std::sin(o.angleTolDeg * kDeg);
    const double sinAxis = std::sin(o.axisTolDeg * kDeg);
    const double joinTol = 4.0 * o.jitterMm;

    // Shapes: primitives linked by coincident constraints (union-find).
    std::map<PrimitiveId, PrimitiveId> parent;
    std::function<PrimitiveId(PrimitiveId)> root = [&](PrimitiveId id) {
        auto it = parent.find(id);
        if (it == parent.end() || it->second == id) return id;
        return it->second = root(it->second);
    };
    auto link = [&](PrimitiveId a, PrimitiveId b) {
        const PrimitiveId ra = root(a), rb = root(b);
        if (ra != rb) parent[ra] = rb;
    };
    auto sameShape = [&](const Primitive& p, const Primitive& q) { return root(p.id) == root(q.id); };

    // Coincident: ends of different primitives that nearly meet.
    for (std::size_t i = 0; i < g.size(); ++i) {
        for (std::size_t j = i + 1; j < g.size(); ++j) {
            const Primitive &p = g[i], &q = g[j];
            if (!p.hasEnds() || !q.hasEnds() || !(inFocus(p) || inFocus(q))) continue;
            for (PointRef rp : {PointRef::Start, PointRef::End})
                for (PointRef rq : {PointRef::Start, PointRef::End}) {
                    const double d = distance(pointOf(p, rp), pointOf(q, rq));
                    if (d <= joinTol && !coincidentPair(p.id, rp, q.id, rq)) {
                        Constraint c;
                        c.type = ConstraintType::Coincident;
                        c.p1 = p.id; c.r1 = rp; c.p2 = q.id; c.r2 = rq;
                        add(c);
                    }
                }
        }
    }

    for (const std::vector<Constraint>* list : {&existing, static_cast<const std::vector<Constraint>*>(&out)})
        for (const auto& e : *list)
            if (e.type == ConstraintType::Coincident) link(e.p1, e.p2);

    // Horizontal / vertical lines.
    for (const auto& p : g) {
        if (p.kind != PrimitiveKind::Line || !inFocus(p)) continue;
        const Vec2 d = normalized(p.b - p.a);
        Constraint c;
        c.p1 = p.id;
        if (std::fabs(d.y) <= sinAxis && !hasType(ConstraintType::Vertical, p.id)) {
            c.type = ConstraintType::Horizontal;
            add(c);
        } else if (std::fabs(d.x) <= sinAxis && !hasType(ConstraintType::Horizontal, p.id)) {
            c.type = ConstraintType::Vertical;
            add(c);
        }
    }
    auto isAxis = [&](PrimitiveId id) {
        return hasType(ConstraintType::Horizontal, id) || hasType(ConstraintType::Vertical, id);
    };
    auto connected = [&](const Primitive& p, const Primitive& q) {
        for (PointRef rp : {PointRef::Start, PointRef::End})
            for (PointRef rq : {PointRef::Start, PointRef::End})
                if (distance(pointOf(p, rp), pointOf(q, rq)) <= joinTol) return true;
        return false;
    };

    // Perpendicular (lines that meet) and parallel, unless both are already axis-aligned.
    for (int pass = 0; pass < 2; ++pass) {
        const ConstraintType type = pass == 0 ? ConstraintType::Perpendicular : ConstraintType::Parallel;
        for (std::size_t i = 0; i < g.size(); ++i)
            for (std::size_t j = i + 1; j < g.size(); ++j) {
                const Primitive &p = g[i], &q = g[j];
                if (p.kind != PrimitiveKind::Line || q.kind != PrimitiveKind::Line) continue;
                if (!(inFocus(p) || inFocus(q))) continue;
                if (isAxis(p.id) && isAxis(q.id)) continue;
                const Vec2 d1 = normalized(p.b - p.a), d2 = normalized(q.b - q.a);
                Constraint c;
                c.type = type;
                c.p1 = p.id;
                c.p2 = q.id;
                if (type == ConstraintType::Perpendicular) {
                    if (std::fabs(dot(d1, d2)) <= sinTol && connected(p, q)) add(c);
                } else {
                    if (std::fabs(cross(d1, d2)) <= sinTol && sameShape(p, q)) add(c);
                }
            }
    }

    // Tangent: a line or arc meeting an arc smoothly at shared ends.
    const double tanCos = std::cos(o.tangentTolDeg * kDeg);
    for (std::size_t i = 0; i < g.size(); ++i)
        for (std::size_t j = 0; j < g.size(); ++j) {
            if (i == j) continue;
            const Primitive &p = g[i], &q = g[j];
            if (q.kind != PrimitiveKind::Arc || !p.hasEnds()) continue;
            if (p.kind == PrimitiveKind::Arc && j < i) continue;  // arc pairs once
            if (!(inFocus(p) || inFocus(q))) continue;
            for (PointRef rp : {PointRef::Start, PointRef::End})
                for (PointRef rq : {PointRef::Start, PointRef::End}) {
                    if (distance(pointOf(p, rp), pointOf(q, rq)) > joinTol) continue;
                    const double cs = std::fabs(dot(tangentAt(p, rp), tangentAt(q, rq)));
                    if (cs >= tanCos) {
                        Constraint c;
                        c.type = ConstraintType::Tangent;
                        c.p1 = p.id; c.r1 = rp; c.p2 = q.id; c.r2 = rq;
                        add(c);
                    }
                }
        }

    // Touching: a line and an arc or circle, or two of those, nearly tangent
    // (they needn't share an end, or be one shape).
    auto touchTol = [&](double r) { return std::max(3.0 * o.jitterMm, 0.06 * r); };
    for (const auto& p : g) {
        if (!p.isRound() || p.construction) continue;
        for (const auto& q : g) {
            if (q.id == p.id || q.construction || !(inFocus(p) || inFocus(q))) continue;
            Constraint c;
            c.type = ConstraintType::Tangent;
            if (q.kind == PrimitiveKind::Line && length(q) > 1e-6) {
                const Vec2 u = normalized(q.b - q.a);
                const double t = dot(p.centre - q.a, u);
                if (t < -touchTol(p.radius) || t > length(q) + touchTol(p.radius)) continue;  // beside the segment
                const double dist = std::fabs(cross(u, p.centre - q.a));
                if (std::fabs(dist - p.radius) > touchTol(p.radius)) continue;
                // Already tangent where they share an end?
                bool atEnd = false;
                for (const auto& e : existing)
                    atEnd = atEnd || (e.type == ConstraintType::Tangent && e.involves(p.id) && e.involves(q.id));
                if (atEnd) continue;
                c.p1 = q.id;
                c.r1 = PointRef::Whole;
                c.p2 = p.id;
                c.r2 = PointRef::Centre;
                add(c);
            } else if (q.isRound() && q.id > p.id) {
                const double dc = distance(p.centre, q.centre);
                const double tol = touchTol(std::min(p.radius, q.radius));
                c.p1 = p.id;
                c.r1 = PointRef::Centre;
                c.p2 = q.id;
                c.r2 = PointRef::Centre;
                if (std::fabs(dc - (p.radius + q.radius)) <= tol) {
                    add(c);
                } else if (dc > tol && std::fabs(dc - std::fabs(p.radius - q.radius)) <= tol) {
                    c.axis = 1;
                    add(c);
                }
            }
        }
    }

    // Symmetric about a construction line: points (ends, centres) of two
    // pieces that nearly mirror each other across it.
    for (const auto& ax : g) {
        if (!ax.construction || ax.kind != PrimitiveKind::Line || length(ax) < 1e-6) continue;
        const Vec2 u = normalized(ax.b - ax.a);
        auto mirror = [&](Vec2 p) {
            const Vec2 f = ax.a + u * dot(p - ax.a, u);
            return f * 2.0 - p;
        };
        struct Pt {
            PrimitiveId id;
            PointRef ref;
            Vec2 pos;
        };
        std::vector<Pt> pts;
        for (const auto& p : g) {
            if (p.id == ax.id || p.construction) continue;
            if (p.hasEnds()) {
                pts.push_back({p.id, PointRef::Start, p.a});
                pts.push_back({p.id, PointRef::End, p.b});
            }
            if (p.isRound()) pts.push_back({p.id, PointRef::Centre, p.centre});
        }
        const double tol = std::max(4.0 * o.jitterMm, 1.0);
        for (std::size_t i = 0; i < pts.size(); ++i)
            for (std::size_t j = i + 1; j < pts.size(); ++j) {
                const Pt &a = pts[i], &b = pts[j];
                if (!(focus.empty() || focus.count(a.id) || focus.count(b.id))) continue;
                if (std::fabs(cross(u, a.pos - ax.a)) <= tol) continue;  // on the line itself
                if (distance(mirror(a.pos), b.pos) > tol) continue;
                if (a.id == b.id && a.ref == b.ref) continue;
                Constraint c;
                c.type = ConstraintType::Symmetric;
                c.p1 = a.id;
                c.r1 = a.ref;
                c.p2 = b.id;
                c.r2 = b.ref;
                c.p3 = ax.id;
                // Not when the two points are already one (joined).
                bool joined = false;
                for (const auto& e : existing)
                    joined = joined || (e.type == ConstraintType::Coincident &&
                                        ((e.p1 == a.id && e.r1 == a.ref && e.p2 == b.id && e.r2 == b.ref) ||
                                         (e.p2 == a.id && e.r2 == a.ref && e.p1 == b.id && e.r1 == b.ref)));
                if (!joined) add(c);
            }
    }

    // Concentric and equal radius.
    for (std::size_t i = 0; i < g.size(); ++i)
        for (std::size_t j = i + 1; j < g.size(); ++j) {
            const Primitive &p = g[i], &q = g[j];
            if (!p.isRound() || !q.isRound()) continue;
            if (!(inFocus(p) || inFocus(q))) continue;
            const double rmin = std::min(p.radius, q.radius);
            Constraint c;
            c.p1 = p.id;
            c.p2 = q.id;
            if (distance(p.centre, q.centre) <= std::max(2.0 * o.jitterMm, o.concentricFraction * rmin)) {
                c.type = ConstraintType::Concentric;
                add(c);
            }
            if (sameShape(p, q) && std::fabs(p.radius - q.radius) <= o.equalFraction * std::max(p.radius, q.radius)) {
                c.type = ConstraintType::EqualRadius;
                add(c);
            }
        }

    // Equal length: pair each focus line with its closest-length partner only.
    for (const auto& p : g) {
        if (p.kind != PrimitiveKind::Line || !inFocus(p)) continue;
        const Primitive* best = nullptr;
        double bestDiff = 1e300;
        for (const auto& q : g) {
            if (q.id == p.id || q.kind != PrimitiveKind::Line || !sameShape(p, q)) continue;
            const double diff = std::fabs(length(p) - length(q));
            if (diff <= o.equalFraction * std::max(length(p), length(q)) && diff < bestDiff) {
                bestDiff = diff;
                best = &q;
            }
        }
        if (best) {
            Constraint c;
            c.type = ConstraintType::EqualLength;
            c.p1 = std::min(p.id, best->id);
            c.p2 = std::max(p.id, best->id);
            add(c);
        }
    }
    return out;
}

namespace {
SolveResult solveConnected(std::vector<Primitive>& g, const std::vector<Constraint>& cons, const SolveOptions& opts);
}  // namespace

SolveResult solveConstraints(std::vector<Primitive>& g, const std::vector<Constraint>& cons,
                             const SolveOptions& opts) {
    // Shapes that no constraint links are independent: solving them one at a
    // time gives the same answer and is far faster than one big system.
    std::map<PrimitiveId, PrimitiveId> parent;
    std::function<PrimitiveId(PrimitiveId)> root = [&](PrimitiveId id) {
        auto it = parent.find(id);
        if (it == parent.end()) return parent[id] = id;
        return it->second == id ? id : it->second = root(it->second);
    };
    for (const auto& c : cons) {
        for (PrimitiveId q : {c.p2, c.p3}) {
            if (!q) continue;
            const PrimitiveId a = root(c.p1), b = root(q);
            if (a != b) parent[a] = b;
        }
    }
    std::map<PrimitiveId, std::vector<Constraint>> groups;
    for (const auto& c : cons) groups[root(c.p1)].push_back(c);

    SolveResult total;
    total.converged = true;
    for (const auto& kv : groups) {
        const SolveResult r = solveConnected(g, kv.second, opts);
        total.converged = total.converged && r.converged;
        total.maxError = std::max(total.maxError, r.maxError);
        total.iterations = std::max(total.iterations, r.iterations);
    }
    return total;
}

namespace {

SolveResult solveConnected(std::vector<Primitive>& g, const std::vector<Constraint>& cons, const SolveOptions& opts) {
    SolveResult res;
    // Only primitives that some valid constraint touches become variables.
    std::map<PrimitiveId, std::size_t> offset;
    std::vector<std::size_t> primIndex;
    std::size_t n = 0;
    std::vector<const Constraint*> active;
    for (const auto& c : cons) {
        std::vector<double> tmp;
        if (!residuals(g, c, tmp)) continue;
        active.push_back(&c);
        for (PrimitiveId id : {c.p1, c.p2, c.p3}) {
            if (id == 0 || offset.count(id)) continue;
            for (std::size_t i = 0; i < g.size(); ++i)
                if (g[i].id == id) {
                    offset[id] = n;
                    primIndex.push_back(i);
                    n += static_cast<std::size_t>(varCount(g[i]));
                }
        }
    }
    if (active.empty()) {
        res.converged = true;
        return res;
    }

    std::vector<double> x(n), x0(n);
    for (std::size_t k : primIndex) readVars(g[k], &x[offset[g[k].id]]);
    x0 = x;
    // A line only used to mirror about stays put if it can: the pieces move
    // to it, not it to them.
    std::vector<double> stay(n, opts.stayWeight);
    {
        std::set<PrimitiveId> named, mirrors;
        for (const Constraint* c : active) {
            if (c->p2) named.insert(c->p1);  // held level or upright is still a mirror line
            if (c->p2) named.insert(c->p2);
            if (c->p3) mirrors.insert(c->p3);
        }
        for (PrimitiveId id : mirrors) {
            if (named.count(id)) continue;
            const std::size_t at = offset[id];
            for (std::size_t k : primIndex)
                if (g[k].id == id)
                    for (int i = 0; i < varCount(g[k]); ++i) stay[at + static_cast<std::size_t>(i)] = 1.0;
        }
    }

    // Characteristic size, for step sizes and the "stay" weight.
    double scale = 1.0;
    for (std::size_t k : primIndex) scale = std::max(scale, length(g[k]));

    auto evaluate = [&](const std::vector<double>& xv, std::vector<double>& r, double& maxCons) {
        for (std::size_t k : primIndex) writeVars(g[k], &xv[offset[g[k].id]]);
        r.clear();
        maxCons = 0;
        for (const Constraint* c : active) {
            const std::size_t before = r.size();
            residuals(g, *c, r);
            double s = 0;
            for (std::size_t i = before; i < r.size(); ++i) s += r[i] * r[i];
            maxCons = std::max(maxCons, std::sqrt(s));
        }
        for (const SolvePin& pin : opts.pins) {
            const auto it = offset.find(pin.id);
            if (it == offset.end()) continue;
            const Primitive* p = nullptr;
            for (std::size_t k : primIndex)
                if (g[k].id == pin.id) p = &g[k];
            if (!p) continue;
            if (pin.ctrlIndex >= 0 && static_cast<std::size_t>(pin.ctrlIndex) < p->ctrl.size()) {
                const Vec2 d = p->ctrl[static_cast<std::size_t>(pin.ctrlIndex)] - pin.pos;
                r.push_back(d.x);
                r.push_back(d.y);
                maxCons = std::max(maxCons, length(d));
            } else if (pin.isRadius) {
                const double e = p->radius - pin.radius;
                r.push_back(e);
                maxCons = std::max(maxCons, std::fabs(e));
            } else {
                const Vec2 d = pointOf(*p, pin.ref) - pin.pos;
                r.push_back(d.x);
                r.push_back(d.y);
                maxCons = std::max(maxCons, length(d));
            }
        }
        // Arcs must keep their ends on their circle.
        for (std::size_t k : primIndex) {
            const Primitive& p = g[k];
            if (p.kind != PrimitiveKind::Arc) continue;
            const double e1 = distance(p.a, p.centre) - p.radius;
            const double e2 = distance(p.b, p.centre) - p.radius;
            r.push_back(e1);
            r.push_back(e2);
            maxCons = std::max(maxCons, std::max(std::fabs(e1), std::fabs(e2)));
        }
        for (std::size_t i = 0; i < n; ++i) r.push_back(stay[i] * (xv[i] - x0[i]));
    };

    std::vector<double> r, rTry, J;
    double maxCons = 0;
    evaluate(x, r, maxCons);
    auto cost = [](const std::vector<double>& v) {
        double s = 0;
        for (double e : v) s += e * e;
        return s;
    };
    double lambda = 1e-3;
    const double h = 1e-7 * scale;
    for (res.iterations = 0; res.iterations < opts.maxIterations && maxCons > opts.tolerance; ++res.iterations) {
        const std::size_t m = r.size();
        J.assign(m * n, 0.0);
        std::vector<double> xp = x;
        std::vector<double> rp;
        double dummy;
        for (std::size_t j = 0; j < n; ++j) {
            xp[j] = x[j] + h;
            evaluate(xp, rp, dummy);
            for (std::size_t i = 0; i < m; ++i) J[i * n + j] = (rp[i] - r[i]) / h;
            xp[j] = x[j];
        }
        evaluate(x, r, maxCons);  // restore geometry for x
        std::vector<double> JtJ(n * n, 0.0), Jtr(n, 0.0);
        for (std::size_t i = 0; i < m; ++i) {
            const double* row = &J[i * n];
            for (std::size_t a = 0; a < n; ++a) {
                if (row[a] == 0.0) continue;
                Jtr[a] += row[a] * r[i];
                for (std::size_t b = 0; b < n; ++b) JtJ[a * n + b] += row[a] * row[b];
            }
        }
        const double c0 = cost(r);
        bool improved = false;
        for (int tries = 0; tries < 10 && !improved; ++tries) {
            std::vector<double> A = JtJ, step(n);
            for (std::size_t a = 0; a < n; ++a) {
                A[a * n + a] += lambda * (JtJ[a * n + a] + 1e-9);
                step[a] = -Jtr[a];
            }
            if (!choleskySolve(A, step, n)) { lambda *= 10; continue; }
            std::vector<double> xt(n);
            for (std::size_t a = 0; a < n; ++a) xt[a] = x[a] + step[a];
            double mc;
            evaluate(xt, rTry, mc);
            if (cost(rTry) < c0) {
                x = xt;
                r = rTry;
                maxCons = mc;
                lambda = std::max(lambda * 0.3, 1e-9);
                improved = true;
            } else {
                lambda *= 10;
            }
        }
        if (!improved) break;
    }
    evaluate(x, r, maxCons);
    res.maxError = maxCons;
    res.converged = maxCons <= opts.tolerance * 10;
    // Satisfying constraints by shrinking something to nothing is not a real
    // solution (e.g. one line both horizontal and vertical).
    for (std::size_t k : primIndex) {
        Primitive before = g[k];
        readVars(before, &x[offset[g[k].id]]);
        writeVars(before, &x0[offset[g[k].id]]);
        const bool byLength = before.kind == PrimitiveKind::Line || before.kind == PrimitiveKind::Spline;
        const double was = byLength ? length(before) : before.radius;
        const double now = byLength ? length(g[k]) : g[k].radius;
        if (was > 0 && now < 0.1 * was) res.converged = false;
    }
    return res;
}

}  // namespace

}  // namespace pensketch
