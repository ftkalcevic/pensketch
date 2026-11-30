#include "pensketch/profile.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace pensketch {

namespace {

double shoelace(const std::vector<Vec2>& p) {
    double a = 0;
    for (std::size_t i = 0, n = p.size(); i < n; ++i) a += cross(p[i], p[(i + 1) % n]);
    return 0.5 * a;
}

double angleOf(Vec2 v) { return std::atan2(v.y, v.x); }

double wrap2Pi(double a) {
    a = std::fmod(a, 2 * kPi);
    if (a < 0) a += 2 * kPi;
    return a;
}

// The polygon of a chain of pieces (each piece's points but its last).
std::vector<Vec2> chainPolygon(const std::vector<Primitive>& pieces, double sampleMm) {
    std::vector<Vec2> out;
    for (const auto& p : pieces) {
        std::vector<Vec2> pts = toPolyline(p, sampleMm);
        if (pts.size() > 1) pts.pop_back();
        out.insert(out.end(), pts.begin(), pts.end());
    }
    return out;
}

// A point well inside the area the rings bound (even-odd): the middle of the
// widest inside span of a few horizontal lines.
Vec2 insidePoint(const std::vector<const std::vector<Vec2>*>& rings) {
    Rect b;
    for (const auto* r : rings)
        for (Vec2 p : *r) b.add(p);
    Vec2 best = b.empty() ? Vec2{} : Vec2{0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY)};
    double bestW = -1;
    for (int k = 1; k <= 15; ++k) {
        const double y = b.minY + (b.maxY - b.minY) * (k / 16.0) + 1e-7;
        std::vector<double> xs;
        for (const auto* r : rings)
            for (std::size_t i = 0, n = r->size(); i < n; ++i) {
                const Vec2 a = (*r)[i], c = (*r)[(i + 1) % n];
                if ((a.y > y) != (c.y > y)) xs.push_back(a.x + (y - a.y) * (c.x - a.x) / (c.y - a.y));
            }
        std::sort(xs.begin(), xs.end());
        for (std::size_t i = 0; i + 1 < xs.size(); i += 2)
            if (xs[i + 1] - xs[i] > bestW) {
                bestW = xs[i + 1] - xs[i];
                best = {0.5 * (xs[i] + xs[i + 1]), y};
            }
    }
    return best;
}

struct Edge {
    Primitive prim;
    int from = 0, to = 0;
    bool alive = true;
};

// Where a point lies along a line or arc (0..1), if it is on it within tol.
std::optional<double> paramOn(const Primitive& p, Vec2 q, double tol) {
    if (p.kind == PrimitiveKind::Line) {
        double t = 0;
        const Vec2 c = closestPointOnSegment(q, p.a, p.b, &t);
        if (distance(c, q) > tol) return std::nullopt;
        return t;
    }
    if (p.kind == PrimitiveKind::Arc || p.kind == PrimitiveKind::Circle) {
        if (std::fabs(distance(q, p.centre) - p.radius) > tol) return std::nullopt;
        const double sw = sweep(p);
        const double start = p.kind == PrimitiveKind::Circle ? 0.0 : angleOf(p.a - p.centre);
        double rel = angleOf(q - p.centre) - start;
        if (sw >= 0) rel = wrap2Pi(rel);
        else rel = -wrap2Pi(-rel);
        const double t = rel / sw;
        if (t < -1e-9 || t > 1 + 1e-9) return std::nullopt;
        return std::clamp(t, 0.0, 1.0);
    }
    return std::nullopt;
}

// The piece between parameters t0 and t1 (a line or an arc).
Primitive subPiece(const Primitive& p, double t0, double t1, Vec2 a, Vec2 b) {
    Primitive q = p.kind == PrimitiveKind::Line ? Primitive::line(a, b)
                                                : Primitive::arcThrough(a, pointAt(p, 0.5 * (t0 + t1)), b);
    q.id = p.id;
    q.source = p.source;
    q.construction = p.construction;
    return q;
}

// Pieces split where another piece's end lands on them, and where straight
// lines cross; a circle with two or more such points becomes arcs.
std::vector<Primitive> splitPieces(const std::vector<Primitive>& in, double tol) {
    std::vector<Vec2> points;
    for (const auto& g : in)
        if (g.hasEnds()) {
            points.push_back(g.a);
            points.push_back(g.b);
        }
    for (std::size_t i = 0; i < in.size(); ++i)
        for (std::size_t j = i + 1; j < in.size(); ++j) {
            const Primitive &a = in[i], &b = in[j];
            if (a.kind != PrimitiveKind::Line || b.kind != PrimitiveKind::Line) continue;
            const Vec2 r = a.b - a.a, s2 = b.b - b.a;
            const double den = cross(r, s2);
            if (std::fabs(den) < 1e-12) continue;
            const double t = cross(b.a - a.a, s2) / den, u = cross(b.a - a.a, r) / den;
            if (t > 1e-6 && t < 1 - 1e-6 && u > 1e-6 && u < 1 - 1e-6) points.push_back(a.a + r * t);
        }
    std::vector<Primitive> out;
    for (const auto& g : in) {
        const bool splittable = g.kind == PrimitiveKind::Line || g.kind == PrimitiveKind::Arc || g.kind == PrimitiveKind::Circle;
        if (!splittable) {
            out.push_back(g);
            continue;
        }
        std::vector<std::pair<double, Vec2>> cuts;
        for (Vec2 q : points) {
            if (g.hasEnds() && (distance(q, g.a) <= tol || distance(q, g.b) <= tol)) continue;
            if (auto t = paramOn(g, q, tol)) {
                bool dup = false;
                for (const auto& c : cuts) dup = dup || distance(c.second, q) <= tol;
                if (!dup) cuts.push_back({*t, q});
            }
        }
        std::sort(cuts.begin(), cuts.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        if (g.kind == PrimitiveKind::Circle) {
            if (cuts.size() < 2) {
                out.push_back(g);
                continue;
            }
            for (std::size_t i = 0; i < cuts.size(); ++i) {
                const auto& c0 = cuts[i];
                const auto& c1 = cuts[(i + 1) % cuts.size()];
                double t1 = c1.first;
                if (i + 1 == cuts.size()) t1 += 1.0;
                Primitive q = Primitive::arcThrough(c0.second, pointAt(g, std::fmod(0.5 * (c0.first + t1), 1.0)), c1.second);
                q.id = g.id;
                q.source = g.source;
                out.push_back(q);
            }
            continue;
        }
        double t0 = 0;
        Vec2 a = g.a;
        for (const auto& c : cuts) {
            out.push_back(subPiece(g, t0, c.first, a, c.second));
            t0 = c.first;
            a = c.second;
        }
        out.push_back(cuts.empty() ? g : subPiece(g, t0, 1.0, a, g.b));
    }
    return out;
}

}  // namespace

bool insidePolygon(const std::vector<Vec2>& poly, Vec2 p) {
    bool in = false;
    for (std::size_t i = 0, n = poly.size(), j = n - 1; i < n; j = i++) {
        const Vec2 a = poly[i], b = poly[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in;
}

Primitive reversedPiece(const Primitive& p) {
    Primitive r = p;
    switch (p.kind) {
        case PrimitiveKind::Line:
            std::swap(r.a, r.b);
            break;
        case PrimitiveKind::Arc:
            std::swap(r.a, r.b);
            r.ccw = !p.ccw;
            break;
        case PrimitiveKind::Spline:
            std::reverse(r.ctrl.begin(), r.ctrl.end());
            r.syncEnds();
            break;
        case PrimitiveKind::Circle:
            break;  // a circle has no direction of its own
    }
    return r;
}

ProfileLoop reversedLoop(const ProfileLoop& l) {
    ProfileLoop r;
    for (std::size_t i = l.pieces.size(); i-- > 0;) {
        r.pieces.push_back(reversedPiece(l.pieces[i]));
        r.sources.push_back(l.sources[i]);
    }
    r.polygon.assign(l.polygon.rbegin(), l.polygon.rend());
    r.area = -l.area;
    return r;
}

std::vector<ProfileLoop> findLoops(const Document& doc, const ProfileOptions& opts) {
    std::vector<ProfileLoop> loops;
    std::vector<Vec2> nodes;
    std::vector<Edge> edges;
    auto nodeFor = [&](Vec2 p) {
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (distance(nodes[i], p) <= opts.joinMm) return static_cast<int>(i);
        nodes.push_back(p);
        return static_cast<int>(nodes.size() - 1);
    };
    std::vector<Primitive> pieces;
    for (const Primitive& g : doc.geometry())
        if (!g.construction) pieces.push_back(g);
    pieces = splitPieces(pieces, opts.joinMm);
    for (const Primitive& g : pieces) {
        if (!g.hasEnds()) {  // a circle or closed spline: a loop by itself
            ProfileLoop l;
            l.pieces.push_back(g);
            l.sources.push_back(g.id);
            l.polygon = chainPolygon(l.pieces, opts.sampleMm);
            l.area = shoelace(l.polygon);
            if (std::fabs(l.area) > 1e-9) loops.push_back(std::move(l));
            continue;
        }
        if (length(g) < opts.joinMm) continue;
        Edge e;
        e.prim = g;
        e.from = nodeFor(g.a);
        e.to = nodeFor(g.b);
        if (e.from == e.to && g.kind == PrimitiveKind::Line) continue;
        edges.push_back(std::move(e));
    }

    // Ends that join nothing can't be in a loop: take them away until none are left.
    for (bool changed = true; changed;) {
        changed = false;
        std::vector<int> degree(nodes.size(), 0);
        for (const auto& e : edges)
            if (e.alive) {
                ++degree[static_cast<std::size_t>(e.from)];
                ++degree[static_cast<std::size_t>(e.to)];
            }
        for (auto& e : edges)
            if (e.alive && (degree[static_cast<std::size_t>(e.from)] < 2 || degree[static_cast<std::size_t>(e.to)] < 2)) {
                e.alive = false;
                changed = true;
            }
    }

    // Half edges: 2 * edge + 0 runs from -> to, + 1 runs back. Each leaves its
    // node in a direction (towards a point a little along it, so curves that
    // leave the same way are told apart).
    const std::size_t nh = edges.size() * 2;
    std::vector<double> dirAngle(nh, 0);
    std::vector<std::vector<std::size_t>> outgoing(nodes.size());
    for (std::size_t i = 0; i < edges.size(); ++i) {
        if (!edges[i].alive) continue;
        const Primitive& p = edges[i].prim;
        const double len = std::max(length(p), 1e-9);
        const double t = std::min(0.1, std::max(0.02, 0.5 / len));
        dirAngle[2 * i] = angleOf(pointAt(p, t) - p.a);
        dirAngle[2 * i + 1] = angleOf(pointAt(p, 1 - t) - p.b);
        outgoing[static_cast<std::size_t>(edges[i].from)].push_back(2 * i);
        outgoing[static_cast<std::size_t>(edges[i].to)].push_back(2 * i + 1);
    }
    auto origin = [&](std::size_t h) { return h % 2 == 0 ? edges[h / 2].from : edges[h / 2].to; };
    auto target = [&](std::size_t h) { return h % 2 == 0 ? edges[h / 2].to : edges[h / 2].from; };

    // Walk the faces: from each unused half edge, at each node turn onto the
    // next edge clockwise from the one we came in on. Bounded faces come out
    // with positive area; each group's outside face with negative area.
    std::vector<bool> used(nh, false);
    for (std::size_t start = 0; start < nh; ++start) {
        if (!edges[start / 2].alive || used[start]) continue;
        std::vector<std::size_t> face;
        std::size_t cur = start;
        bool ok = true;
        for (std::size_t guard = 0; guard <= nh; ++guard) {
            used[cur] = true;
            face.push_back(cur);
            const std::size_t twin = cur ^ 1u;
            const auto& outs = outgoing[static_cast<std::size_t>(target(cur))];
            std::size_t next = twin;
            double best = 1e9;
            for (std::size_t o : outs) {
                double d = wrap2Pi(dirAngle[twin] - dirAngle[o]);
                if (o == twin || d < 1e-12) d = 2 * kPi;
                if (d < best) {
                    best = d;
                    next = o;
                }
            }
            cur = next;
            if (cur == start) break;
            if (used[cur]) {
                ok = false;
                break;
            }
        }
        if (!ok || cur != start) continue;
        ProfileLoop l;
        for (std::size_t h : face) {
            const Edge& e = edges[h / 2];
            Primitive p = h % 2 == 0 ? e.prim : reversedPiece(e.prim);
            // Ends exactly on the nodes, so the pieces chain.
            const Vec2 a = nodes[static_cast<std::size_t>(origin(h))], b = nodes[static_cast<std::size_t>(target(h))];
            if (p.kind == PrimitiveKind::Line) {
                p.a = a;
                p.b = b;
            } else if (p.kind == PrimitiveKind::Arc) {
                Primitive q = Primitive::arcThrough(a, pointAt(p, 0.5), b);
                q.id = p.id;
                q.source = p.source;
                q.construction = p.construction;
                p = q;
            } else if (p.kind == PrimitiveKind::Spline && !p.ctrl.empty()) {
                p.ctrl.front() = a;
                p.ctrl.back() = b;
                p.syncEnds();
            }
            l.pieces.push_back(p);
            l.sources.push_back(e.prim.id);
        }
        l.polygon = chainPolygon(l.pieces, opts.sampleMm);
        l.area = shoelace(l.polygon);
        if (l.area > 1e-9) loops.push_back(std::move(l));
    }
    return loops;
}

std::vector<Region> findRegions(const Document& doc, const ProfileOptions& opts) {
    const std::vector<ProfileLoop> loops = findLoops(doc, opts);
    const std::size_t n = loops.size();
    std::vector<Vec2> inner(n);
    for (std::size_t i = 0; i < n; ++i) inner[i] = insidePoint({&loops[i].polygon});
    // contains[i][j]: loop j lies inside loop i.
    std::vector<std::vector<bool>> contains(n, std::vector<bool>(n, false));
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = 0; j < n; ++j)
            contains[i][j] = i != j && std::fabs(loops[j].area) < std::fabs(loops[i].area) &&
                             insidePolygon(loops[i].polygon, inner[j]);
    std::vector<Region> out;
    for (std::size_t i = 0; i < n; ++i) {
        Region r;
        r.outer = loops[i];
        r.area = std::fabs(loops[i].area);
        for (std::size_t j = 0; j < n; ++j) {
            if (!contains[i][j]) continue;
            bool direct = true;
            for (std::size_t k = 0; k < n && direct; ++k)
                if (k != j && contains[i][k] && contains[k][j]) direct = false;
            if (!direct) continue;
            r.holes.push_back(loops[j]);
            r.area -= std::fabs(loops[j].area);
        }
        std::vector<const std::vector<Vec2>*> rings{&r.outer.polygon};
        for (const auto& h : r.holes) rings.push_back(&h.polygon);
        r.inside = insidePoint(rings);
        out.push_back(std::move(r));
    }
    return out;
}

int regionAt(const std::vector<Region>& regions, Vec2 p) {
    int best = -1;
    for (std::size_t i = 0; i < regions.size(); ++i) {
        const Region& r = regions[i];
        if (!insidePolygon(r.outer.polygon, p)) continue;
        bool inHole = false;
        for (const auto& h : r.holes) inHole = inHole || insidePolygon(h.polygon, p);
        if (inHole) continue;
        if (best < 0 || r.area < regions[static_cast<std::size_t>(best)].area) best = static_cast<int>(i);
    }
    return best;
}

std::vector<Vec2> regionFillPolygon(const Region& r) {
    std::vector<Vec2> out = r.outer.polygon;
    if (out.empty()) return out;
    const Vec2 o0 = out.front();
    const bool outerPos = shoelace(r.outer.polygon) > 0;
    for (const auto& h : r.holes) {
        std::vector<Vec2> ring = h.polygon;
        if (ring.empty()) continue;
        if ((shoelace(ring) > 0) == outerPos) std::reverse(ring.begin(), ring.end());
        std::size_t k = 0;
        for (std::size_t i = 1; i < ring.size(); ++i)
            if (distance(ring[i], o0) < distance(ring[k], o0)) k = i;
        out.push_back(o0);
        for (std::size_t i = 0; i <= ring.size(); ++i) out.push_back(ring[(k + i) % ring.size()]);
        out.push_back(o0);
    }
    return out;
}

// ---- Triangulation: ear clipping with holes bridged in ----

namespace {

bool segmentsCross(Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    // Proper crossing only (touching at ends doesn't count).
    const double d1 = cross(b - a, c - a), d2 = cross(b - a, d - a);
    const double d3 = cross(d - c, a - c), d4 = cross(d - c, b - c);
    return ((d1 > 1e-12 && d2 < -1e-12) || (d1 < -1e-12 && d2 > 1e-12)) &&
           ((d3 > 1e-12 && d4 < -1e-12) || (d3 < -1e-12 && d4 > 1e-12));
}

bool inTriangle(Vec2 p, Vec2 a, Vec2 b, Vec2 c) {
    const double d1 = cross(b - a, p - a), d2 = cross(c - b, p - b), d3 = cross(a - c, p - c);
    return d1 >= -1e-12 && d2 >= -1e-12 && d3 >= -1e-12;
}

}  // namespace

std::vector<std::size_t> triangulate(const std::vector<std::vector<Vec2>>& rings) {
    std::vector<Vec2> pts;
    std::vector<std::vector<std::size_t>> ringIdx;
    for (const auto& r : rings) {
        std::vector<std::size_t> idx;
        for (Vec2 p : r) {
            idx.push_back(pts.size());
            pts.push_back(p);
        }
        ringIdx.push_back(std::move(idx));
    }
    if (ringIdx.empty() || ringIdx[0].size() < 3) return {};
    auto area = [&](const std::vector<std::size_t>& idx) {
        double a = 0;
        for (std::size_t i = 0; i < idx.size(); ++i) a += cross(pts[idx[i]], pts[idx[(i + 1) % idx.size()]]);
        return 0.5 * a;
    };
    // Outer counter-clockwise (positive), holes clockwise.
    std::vector<std::size_t> poly = ringIdx[0];
    if (area(poly) < 0) std::reverse(poly.begin(), poly.end());
    std::vector<std::vector<std::size_t>> holes;
    for (std::size_t i = 1; i < ringIdx.size(); ++i) {
        if (ringIdx[i].size() < 3) continue;
        auto h = ringIdx[i];
        if (area(h) > 0) std::reverse(h.begin(), h.end());
        holes.push_back(std::move(h));
    }
    // Holes with the rightmost points first, each bridged to the nearest
    // polygon point it can see.
    std::sort(holes.begin(), holes.end(), [&](const auto& a, const auto& b) {
        double ma = -1e300, mb = -1e300;
        for (auto i : a) ma = std::max(ma, pts[i].x);
        for (auto i : b) mb = std::max(mb, pts[i].x);
        return ma > mb;
    });
    for (std::size_t hi = 0; hi < holes.size(); ++hi) {
        const auto& h = holes[hi];
        std::size_t m = 0;
        for (std::size_t i = 1; i < h.size(); ++i)
            if (pts[h[i]].x > pts[h[m]].x) m = i;
        const Vec2 M = pts[h[m]];
        std::vector<std::size_t> order(poly.size());
        for (std::size_t i = 0; i < poly.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(),
                  [&](std::size_t a, std::size_t b) { return distance(pts[poly[a]], M) < distance(pts[poly[b]], M); });
        std::size_t pick = order.front();
        for (std::size_t cand : order) {
            const Vec2 P = pts[poly[cand]];
            bool clear = true;
            for (std::size_t i = 0; i < poly.size() && clear; ++i)
                clear = !segmentsCross(M, P, pts[poly[i]], pts[poly[(i + 1) % poly.size()]]);
            for (std::size_t k = hi; k < holes.size() && clear; ++k)
                for (std::size_t i = 0; i < holes[k].size() && clear; ++i)
                    clear = !segmentsCross(M, P, pts[holes[k][i]], pts[holes[k][(i + 1) % holes[k].size()]]);
            if (clear) {
                pick = cand;
                break;
            }
        }
        // poly[..pick], hole from m round to m, back to poly[pick], rest.
        std::vector<std::size_t> merged(poly.begin(), poly.begin() + static_cast<std::ptrdiff_t>(pick) + 1);
        for (std::size_t i = 0; i <= h.size(); ++i) merged.push_back(h[(m + i) % h.size()]);
        merged.insert(merged.end(), poly.begin() + static_cast<std::ptrdiff_t>(pick), poly.end());
        poly = std::move(merged);
    }
    // Clip ears.
    std::vector<std::size_t> tris;
    std::vector<std::size_t> v = poly;
    std::size_t guard = 0;
    while (v.size() > 3 && guard++ < 100000) {
        const std::size_t n = v.size();
        bool clipped = false;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t ia = v[(i + n - 1) % n], ib = v[i], ic = v[(i + 1) % n];
            const Vec2 a = pts[ia], b = pts[ib], c = pts[ic];
            if (cross(b - a, c - b) <= 1e-12) continue;  // reflex or flat
            bool empty = true;
            for (std::size_t k = 0; k < n && empty; ++k) {
                const std::size_t ik = v[k];
                const Vec2 p = pts[ik];
                if (ik == ia || ik == ib || ik == ic || p == a || p == b || p == c) continue;
                empty = !inTriangle(p, a, b, c);
            }
            if (!empty) continue;
            tris.insert(tris.end(), {ia, ib, ic});
            v.erase(v.begin() + static_cast<std::ptrdiff_t>(i));
            clipped = true;
            break;
        }
        if (!clipped) {
            // Degenerate (flat or touching) points: drop one that adds nothing.
            std::size_t worst = 0;
            double best = 1e300;
            for (std::size_t i = 0; i < n; ++i) {
                const Vec2 a = pts[v[(i + n - 1) % n]], b = pts[v[i]], c = pts[v[(i + 1) % n]];
                const double cr = std::fabs(cross(b - a, c - b));
                if (cr < best) {
                    best = cr;
                    worst = i;
                }
            }
            v.erase(v.begin() + static_cast<std::ptrdiff_t>(worst));
        }
    }
    if (v.size() == 3 && cross(pts[v[1]] - pts[v[0]], pts[v[2]] - pts[v[1]]) > 1e-12)
        tris.insert(tris.end(), {v[0], v[1], v[2]});
    return tris;
}

}  // namespace pensketch
