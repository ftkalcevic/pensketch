#include "pensketch/dimension.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "pensketch/text.h"

namespace pensketch {

namespace {

const Primitive* find(const std::vector<Primitive>& g, PrimitiveId id) {
    for (const auto& p : g)
        if (p.id == id) return &p;
    return nullptr;
}

// How far along direction u a horizontal text box of w x h reaches each way.
double halfExtentAlong(Vec2 u, double w, double h) { return 0.5 * (std::fabs(u.x) * w + std::fabs(u.y) * h); }

double angleOf(Vec2 v) { return std::atan2(v.y, v.x); }

// Is direction d within the arc's sweep?
bool withinArc(const Primitive& p, Vec2 d) {
    if (p.kind != PrimitiveKind::Arc) return true;
    const double s = sweep(p);
    double rel = angleOf(d) - angleOf(p.a - p.centre);
    while (rel < 0) rel += 2 * kPi;
    while (rel >= 2 * kPi) rel -= 2 * kPi;
    return s >= 0 ? rel <= s : (2 * kPi - rel) <= -s || rel == 0;
}

}  // namespace

bool isDimension(ConstraintType t) {
    return t == ConstraintType::Distance || t == ConstraintType::Radius || t == ConstraintType::PairDistance ||
           t == ConstraintType::Angle;
}

PointRef normalisePick(const Primitive& p, PointRef r) {
    // Arcs and circles count by their centre; a line's middle is its Centre.
    if (r == PointRef::Whole && p.isRound()) return PointRef::Centre;
    return r;
}

std::optional<ConstraintType> pairDimensionKind(const Primitive& a, PointRef ra, const Primitive& b, PointRef rb) {
    ra = normalisePick(a, ra);
    rb = normalisePick(b, rb);
    const bool wa = ra == PointRef::Whole, wb = rb == PointRef::Whole;
    if ((wa && a.kind == PrimitiveKind::Spline) || (wb && b.kind == PrimitiveKind::Spline)) return std::nullopt;
    if (a.id == b.id && (wa || wb || ra == rb)) return std::nullopt;  // the same thing twice
    if (wa && wb) {
        const double c = std::fabs(dot(normalized(a.b - a.a), normalized(b.b - b.a)));
        return c > std::cos(5.0 * kPi / 180.0) ? ConstraintType::PairDistance : ConstraintType::Angle;
    }
    return ConstraintType::PairDistance;
}

std::optional<ConstraintType> pairDimensionKind(const Primitive& a, const Primitive& b) {
    return pairDimensionKind(a, PointRef::Whole, b, PointRef::Whole);
}

std::uint8_t defaultAxis(Vec2 pa, Vec2 pb) {
    const Vec2 d = pb - pa;
    if (std::fabs(d.y) < 0.1 * std::fabs(d.x)) return 1;  // nearly level: horizontal
    if (std::fabs(d.x) < 0.1 * std::fabs(d.y)) return 2;  // nearly upright: vertical
    return 0;
}

double measuredDimension(const Constraint& c, const std::vector<Primitive>& geometry) {
    const Primitive* a = find(geometry, c.p1);
    if (!a) return 0;
    if (c.type == ConstraintType::PairDistance || c.type == ConstraintType::Angle) {
        const Primitive* b = find(geometry, c.p2);
        return b ? pairMeasure(*a, *b, c) : 0;
    }
    return measuredValue(*a, c.type);
}

std::optional<ConstraintType> dimensionKindFor(const Primitive& p) {
    if (p.kind == PrimitiveKind::Line) return ConstraintType::Distance;
    if (p.isRound()) return ConstraintType::Radius;
    return std::nullopt;
}

double measuredValue(const Primitive& p, ConstraintType kind) {
    return kind == ConstraintType::Distance ? length(p) : p.radius;
}

std::string formatMm(double v) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.2f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

std::string dimensionText(const Constraint& c, const std::vector<Primitive>& geometry) {
    double v = c.value;
    if (c.driven) v = measuredDimension(c, geometry);
    std::string t = c.type == ConstraintType::Angle ? formatMm(v) + "\xC2\xB0"  // degrees
                                                     : (c.type == ConstraintType::Radius ? "R" : "") + formatMm(v) + " mm";
    return c.driven ? "(" + t + ")" : t;
}

std::optional<double> parseDimensionValue(const std::string& text, bool isRadius) {
    std::string s;
    bool diameter = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        if (ch == 0xC3 && i + 1 < text.size() &&
            (static_cast<unsigned char>(text[i + 1]) == 0x98 || static_cast<unsigned char>(text[i + 1]) == 0xB8)) {
            diameter = true;  // Ø or ø
            ++i;
            continue;
        }
        if (ch == ',') s += '.';
        else if ((ch >= '0' && ch <= '9') || ch == '.') s += static_cast<char>(ch);
        else if (ch == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xB0) ++i;  // °
        else if (ch == ' ' || ch == 'R' || ch == 'r' || ch == 'm' || ch == 'M') continue;
        else if (ch == 'D' || ch == 'd') diameter = true;
        else return std::nullopt;
    }
    if (s.empty()) return std::nullopt;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (!end || *end != 0 || !(v > 0) || !std::isfinite(v)) return std::nullopt;
    return diameter && isRadius ? v / 2 : v;
}

double roundDimension(double v) { return std::round(v * 10.0) / 10.0; }

Vec2 defaultDimensionOffset(const Primitive& p, ConstraintType kind, Vec2 shapeCentre, double gapMm) {
    if (kind == ConstraintType::Distance) {
        const Vec2 mid = (p.a + p.b) * 0.5;
        const Vec2 n = perp(normalized(p.b - p.a));
        const double side = dot(shapeCentre - mid, n) > 0 ? -1.0 : 1.0;  // away from the shape
        return {side * gapMm, 0};
    }
    if (p.kind == PrimitiveKind::Arc) return normalized(pointAt(p, 0.5) - p.centre);
    return normalized(Vec2{1, -1});  // up and to the right (y down)
}

Vec2 defaultPairOffset(const Constraint& c, const std::vector<Primitive>& geometry, double gapMm) {
    const Primitive* pa = find(geometry, c.p1);
    const Primitive* pb = find(geometry, c.p2);
    if (!pa || !pb) return {};
    const Primitive& a = *pa;
    const Primitive& b = *pb;
    if (c.type == ConstraintType::Angle) return {std::max(gapMm * 2.0, 0.3 * std::min(length(a), length(b))), 0};
    const bool wa = c.r1 == PointRef::Whole && a.kind == PrimitiveKind::Line;
    const bool wb = c.r2 == PointRef::Whole && b.kind == PrimitiveKind::Line;
    if (!wa && !wb) return {gapMm, 0};  // point to point: set off to one side
    if (wa != wb) return {0, 0};        // point to line: straight across
    if (a.kind == PrimitiveKind::Line && b.kind == PrimitiveKind::Line) {
        // Along the first line, where the two overlap (or its middle).
        const Vec2 u = normalized(a.b - a.a);
        const double t0 = 0, t1 = length(a);
        const double s0 = dot(b.a - a.a, u), s1 = dot(b.b - a.a, u);
        const double lo = std::max(t0, std::min(s0, s1)), hi = std::min(t1, std::max(s0, s1));
        return {lo <= hi ? 0.5 * (lo + hi) : 0.5 * t1, 0};
    }
    return {0, 0};
}

namespace {

// |<-- text -->| between two points, with arrows pointing out to them and the
// text in a gap (or beside the line when it's short).
void measureLine(DimensionLayout& L, Vec2 A, Vec2 B, double arrowLen, double arrowW, double gap) {
    const double len = distance(A, B);
    if (len < 1e-9) return;
    const Vec2 u = normalized(B - A), n = perp(u);
    const Vec2 M = (A + B) * 0.5;
    const double half = halfExtentAlong(u, L.textWidth, L.textHeight) + gap;
    if (len > 2 * half + 2 * arrowLen) {
        L.lines.push_back({A, M - u * half});
        L.lines.push_back({M + u * half, B});
        L.textCentre = M;
        L.arrows.push_back({A, A + u * arrowLen + n * arrowW, A + u * arrowLen - n * arrowW});
        L.arrows.push_back({B, B - u * arrowLen + n * arrowW, B - u * arrowLen - n * arrowW});
    } else {
        // Short: arrows outside pointing in, the text beside.
        L.lines.push_back({A - u * (arrowLen * 1.8), B + u * (arrowLen * 1.8)});
        L.arrows.push_back({A, A - u * arrowLen + n * arrowW, A - u * arrowLen - n * arrowW});
        L.arrows.push_back({B, B + u * arrowLen + n * arrowW, B + u * arrowLen - n * arrowW});
        L.textCentre = M + n * (halfExtentAlong(n, L.textWidth, L.textHeight) + gap);
    }
    L.ok = true;
}

// A dashed-style extension: from the nearer end of a line out to p, if p is past it.
void extendTo(DimensionLayout& L, const Primitive& ln, Vec2 p, double gap) {
    const Vec2 u = normalized(ln.b - ln.a);
    const double t = dot(p - ln.a, u), len = length(ln);
    if (t < 0) L.lines.push_back({ln.a - u * gap, p - u * gap});
    else if (t > len) L.lines.push_back({ln.b + u * gap, p + u * gap});
}

}  // namespace

DimensionLayout layoutDimension(const Constraint& c, const std::vector<Primitive>& geometry, double textMm) {
    DimensionLayout L;
    const Primitive* p = find(geometry, c.p1);
    if (!p || !isDimension(c.type)) return L;
    L.text = dimensionText(c, geometry);
    L.textHeight = textMm;
    L.textWidth = estimateTextWidthMm(L.text, textMm);
    const double arrowLen = textMm * 0.9, arrowW = textMm * 0.3, gap = textMm * 0.3;
    if (c.type == ConstraintType::PairDistance || c.type == ConstraintType::Angle) {
        const Primitive* q = find(geometry, c.p2);
        if (!q) return L;
        const Primitive& a = *p;
        const Primitive& b = *q;
        const bool la = a.kind == PrimitiveKind::Line, lb = b.kind == PrimitiveKind::Line;
        if (c.type == ConstraintType::Angle) {
            if (!la || !lb) return L;
            const auto x = lineIntersection(a, b);
            if (!x) return L;
            // The other angle: the first line's arm the other way (out past where they meet).
            const Vec2 d1 = armDirection(a, *x) * (c.supplement ? -1.0 : 1.0);
            const Vec2 d2 = armDirection(b, *x);
            const double r = std::max(c.dimOffset.x, textMm * 2.0);
            // The arc from one arm to the other, the short way round.
            const double a1 = angleOf(d1);
            double sw = angleOf(d2) - a1;
            while (sw > kPi) sw -= 2 * kPi;
            while (sw < -kPi) sw += 2 * kPi;
            const int n = 24;
            Vec2 prev = *x + d1 * r;
            for (int i = 1; i <= n; ++i) {
                const double t = a1 + sw * i / n;
                const Vec2 q2 = *x + Vec2{std::cos(t), std::sin(t)} * r;
                L.lines.push_back({prev, q2});
                prev = q2;
            }
            // Extension along each arm if the arc is beyond the line's end.
            extendTo(L, a, *x + d1 * r, gap);
            extendTo(L, b, *x + d2 * r, gap);
            // Arrows at both ends of the arc, along it.
            const double dir = sw >= 0 ? 1.0 : -1.0;
            const Vec2 e1 = *x + d1 * r, e2 = *x + d2 * r;
            const Vec2 t1 = perp(d1) * dir, t2 = perp(d2) * -dir;  // pointing out of the arc
            L.arrows.push_back({e1, e1 + t1 * arrowLen + d1 * arrowW, e1 + t1 * arrowLen - d1 * arrowW});
            L.arrows.push_back({e2, e2 + t2 * arrowLen + d2 * arrowW, e2 + t2 * arrowLen - d2 * arrowW});
            const double mid = a1 + sw * 0.5;
            const Vec2 md{std::cos(mid), std::sin(mid)};
            L.textCentre = *x + md * (r + halfExtentAlong(md, L.textWidth, L.textHeight) + gap);
            L.ok = true;
            return L;
        }
        const bool wa = la && c.r1 == PointRef::Whole, wb = lb && c.r2 == PointRef::Whole;
        const Vec2 pa = pointOf(a, c.r1), pb = pointOf(b, c.r2);
        if (wa && wb) {
            // Parallel lines: straight across from the first to the second.
            const Vec2 u = normalized(a.b - a.a);
            const Vec2 A = a.a + u * c.dimOffset.x;
            const Vec2 nb = perp(normalized(b.b - b.a));
            const Vec2 B = A - nb * dot(A - b.a, nb);  // foot on the second line
            extendTo(L, a, A, gap);
            extendTo(L, b, B, gap);
            measureLine(L, A, B, arrowLen, arrowW, gap);
            return L;
        }
        if (wa || wb) {
            // A point (an end, a middle, a centre) from a line: straight across.
            const Primitive& ln = wa ? a : b;
            const Vec2 pt = wa ? pb : pa;
            const Vec2 u = normalized(ln.b - ln.a);
            const Vec2 F = ln.a + u * dot(pt - ln.a, u);
            L.dots.push_back(pt);
            extendTo(L, ln, F, gap);
            measureLine(L, pt, F, arrowLen, arrowW, gap);
            return L;
        }
        L.dots.push_back(pa);
        L.dots.push_back(pb);
        const double d = c.dimOffset.x;
        if (c.axis == 1 || c.axis == 2) {
            // Horizontal (or vertical) only: the dimension line runs level (or
            // upright), d mm from the first point, with extension lines to it.
            const bool h = c.axis == 1;
            const double at = (h ? pa.y : pa.x) + d;
            const Vec2 A = h ? Vec2{pa.x, at} : Vec2{at, pa.y};
            const Vec2 B = h ? Vec2{pb.x, at} : Vec2{at, pb.y};
            for (const auto& [from, to] : {std::pair<Vec2, Vec2>{pa, A}, std::pair<Vec2, Vec2>{pb, B}}) {
                const Vec2 e = to - from;
                if (length(e) > gap) {
                    const Vec2 ue = normalized(e);
                    L.lines.push_back({from + ue * gap, to + ue * (gap * 1.5)});
                }
            }
            measureLine(L, A, B, arrowLen, arrowW, gap);
            return L;
        }
        // Point to point, straight: set off to one side with extension lines.
        const Vec2 u = distance(pa, pb) > 1e-9 ? normalized(pb - pa) : Vec2{1, 0};
        const Vec2 n = perp(u);
        const Vec2 A = pa + n * d, B = pb + n * d;
        const double side = d >= 0 ? 1.0 : -1.0;
        if (std::fabs(d) > gap) {
            L.lines.push_back({pa + n * (side * gap), A + n * (side * gap * 1.5)});
            L.lines.push_back({pb + n * (side * gap), B + n * (side * gap * 1.5)});
        }
        measureLine(L, A, B, arrowLen, arrowW, gap);
        return L;
    }
    if (c.type == ConstraintType::Distance) {
        if (p->kind != PrimitiveKind::Line || length(*p) < 1e-9) return L;
        const Vec2 u = normalized(p->b - p->a), n = perp(u);
        const double d = c.dimOffset.x;
        const double side = d >= 0 ? 1.0 : -1.0;
        const Vec2 A = p->a + n * d, B = p->b + n * d;
        // Extension lines: a small gap off the line, past the dimension line a little.
        L.lines.push_back({p->a + n * (side * gap), A + n * (side * gap * 1.5)});
        L.lines.push_back({p->b + n * (side * gap), B + n * (side * gap * 1.5)});
        const Vec2 M = (A + B) * 0.5;
        const double half = halfExtentAlong(u, L.textWidth, L.textHeight) + gap;
        const double len = distance(A, B);
        if (len > 2 * half + 2 * arrowLen) {
            // |<---- text ---->|: the text sits in a gap in the dimension line.
            L.lines.push_back({A, M - u * half});
            L.lines.push_back({M + u * half, B});
            L.textCentre = M;
        } else {
            // Too short for the text inside: the line whole, the text beside it.
            L.lines.push_back({A, B});
            L.textCentre = M + n * (side * (halfExtentAlong(n, L.textWidth, L.textHeight) + gap));
        }
        // Arrowheads at both ends, pointing out to the extension lines.
        L.arrows.push_back({A, A + u * arrowLen + n * arrowW, A + u * arrowLen - n * arrowW});
        L.arrows.push_back({B, B - u * arrowLen + n * arrowW, B - u * arrowLen - n * arrowW});
        L.ok = true;
        return L;
    }
    // Radius: from the centre to the arc, the arrow on the arc.
    if (!p->isRound() || p->radius <= 0) return L;
    Vec2 dir = length(c.dimOffset) > 1e-9 ? normalized(c.dimOffset) : Vec2{std::sqrt(0.5), -std::sqrt(0.5)};
    if (!withinArc(*p, dir)) dir = normalized(pointAt(*p, 0.5) - p->centre);
    const Vec2 C = p->centre, P = C + dir * p->radius;
    L.dots.push_back(C);
    const double half = halfExtentAlong(dir, L.textWidth, L.textHeight) + gap;
    if (p->radius > 2 * half + arrowLen + gap) {
        // . ---- R10 mm ---->)
        const Vec2 M = C + dir * (0.5 * (p->radius - arrowLen));
        L.lines.push_back({C, M - dir * half});
        L.lines.push_back({M + dir * half, P});
        L.textCentre = M;
    } else {
        // Small: the leader runs on past the arc to the text outside.
        L.lines.push_back({C, P + dir * (arrowLen + gap)});
        L.textCentre = P + dir * (arrowLen + gap + half);
    }
    const Vec2 n = perp(dir);
    L.arrows.push_back({P, P - dir * arrowLen + n * arrowW, P - dir * arrowLen - n * arrowW});
    L.ok = true;
    return L;
}

std::optional<ConstraintId> hitDimension(const std::vector<Constraint>& constraints,
                                         const std::vector<Primitive>& geometry, Vec2 p, double textMm, double slop) {
    std::optional<ConstraintId> best;
    double bestD = 1e300;
    for (const auto& c : constraints) {
        if (!isDimension(c.type)) continue;
        const DimensionLayout L = layoutDimension(c, geometry, textMm);
        if (!L.ok) continue;
        const double dx = std::fabs(p.x - L.textCentre.x), dy = std::fabs(p.y - L.textCentre.y);
        if (dx > 0.5 * L.textWidth + slop || dy > 0.5 * L.textHeight + slop) continue;
        const double d = std::hypot(dx, dy);
        if (d < bestD) {
            bestD = d;
            best = c.id;
        }
    }
    return best;
}

void moveDimension(Constraint& c, const std::vector<Primitive>& geometry, Vec2 at) {
    const Primitive* p = find(geometry, c.p1);
    if (!p) return;
    if (c.type == ConstraintType::Distance && p->kind == PrimitiveKind::Line) {
        const Vec2 n = perp(normalized(p->b - p->a));
        double d = dot(at - p->a, n);
        if (std::fabs(d) < 1e-6) d = 1e-6;
        c.dimOffset = {d, 0};
    } else if (c.type == ConstraintType::Radius && p->isRound()) {
        const Vec2 d = at - p->centre;
        if (length(d) > 1e-9) c.dimOffset = normalized(d);
    } else if (c.type == ConstraintType::PairDistance || c.type == ConstraintType::Angle) {
        const Primitive* q = find(geometry, c.p2);
        if (!q) return;
        if (c.type == ConstraintType::Angle) {
            if (auto x = lineIntersection(*p, *q)) c.dimOffset = {std::max(1.0, distance(at, *x)), 0};
        } else {
            const bool wa = p->kind == PrimitiveKind::Line && c.r1 == PointRef::Whole;
            const bool wb = q->kind == PrimitiveKind::Line && c.r2 == PointRef::Whole;
            const Vec2 pa = pointOf(*p, c.r1), pb = pointOf(*q, c.r2);
            if (wa && wb) {
                c.dimOffset = {dot(at - p->a, normalized(p->b - p->a)), 0};  // slides along the lines
            } else if (!wa && !wb) {
                if (c.axis == 1) c.dimOffset = {at.y - pa.y, 0};
                else if (c.axis == 2) c.dimOffset = {at.x - pa.x, 0};
                else {
                    const Vec2 u = distance(pa, pb) > 1e-9 ? normalized(pb - pa) : Vec2{1, 0};
                    c.dimOffset = {dot(at - pa, perp(u)), 0};
                }
            }  // a point from a line sits straight across: nothing to move
        }
    }
}

}  // namespace pensketch
