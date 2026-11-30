#include "pensketch/sketch3d.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <cstdio>

#include "pensketch/dimension.h"
#include "pensketch/fitting.h"

namespace pensketch {

bool g_debug3d = false;
#define DBG3(...) do { if (g_debug3d) std::fprintf(stderr, __VA_ARGS__); } while (0)

namespace {

// Internally the page is turned y up ("math" coordinates), so angles read
// the usual way round.
Vec2 up(Vec2 p) { return {p.x, -p.y}; }

struct Seg {
    Vec2 a, b;  // math coordinates
    StrokeId stroke = 0;
    int va = -1, vb = -1;
    int axis = -1;  // 0 X, 1 Y, 2 Z, -1 none
    double len() const { return distance(a, b); }
};

struct Ell {
    EllipseFit f;  // math coordinates
    StrokeId stroke = 0;
};

double angleOf(Vec2 d) {  // [0, pi)
    double a = std::atan2(d.y, d.x);
    if (a < 0) a += kPi;
    if (a >= kPi) a -= kPi;
    return a;
}

double angleDiff(double a, double b) {  // between two undirected directions, [0, pi/2]
    double d = std::fabs(a - b);
    while (d > kPi) d -= kPi;
    return std::min(d, kPi - d);
}

struct Cluster {
    double angle = 0;
    double weight = 0;
    Vec2 sum;  // doubled-angle average
};

std::vector<Cluster> clusterAngles(const std::vector<Seg>& segs, double tol) {
    std::vector<const Seg*> order;
    for (const auto& s : segs) order.push_back(&s);
    std::sort(order.begin(), order.end(), [](const Seg* x, const Seg* y) { return x->len() > y->len(); });
    std::vector<Cluster> cs;
    for (const Seg* s : order) {
        const double a = angleOf(s->b - s->a);
        Cluster* best = nullptr;
        for (auto& c : cs)
            if (angleDiff(c.angle, a) < tol && (!best || angleDiff(c.angle, a) < angleDiff(best->angle, a))) best = &c;
        if (!best) {
            cs.push_back({});
            best = &cs.back();
        }
        best->sum += Vec2{std::cos(2 * a), std::sin(2 * a)} * s->len();
        best->weight += s->len();
        double m = 0.5 * std::atan2(best->sum.y, best->sum.x);
        if (m < 0) m += kPi;
        best->angle = m;
    }
    std::sort(cs.begin(), cs.end(), [](const Cluster& x, const Cluster& y) { return x.weight > y.weight; });
    return cs;
}

struct Axes {
    std::array<Vec2, 3> dir;  // math coordinates, unit: +X, +Y, +Z
    std::array<double, 3> k{1, 1, 1};
    bool oblique = false;
};

Vec2 dirFromAngle(double a, bool wantUp) {
    Vec2 d{std::cos(a), std::sin(a)};
    if (wantUp ? d.y < 0 : d.x < 0) d = d * -1.0;
    return d;
}

// The three axis directions of one object, from its edges (and, where it
// shows only one direction besides vertical, the page's other objects).
std::optional<Axes> findAxes(const std::vector<Seg>& segs, const std::vector<Cluster>& page, double tol) {
    const auto cs = clusterAngles(segs, tol);
    const double vertTol = 15.0 * kPi / 180;
    const double horizTol = 15.0 * kPi / 180;
    std::vector<double> others;
    bool haveVertical = false;
    for (const auto& c : cs) {
        if (angleDiff(c.angle, kPi / 2) < vertTol) {
            haveVertical = true;
            continue;
        }
        others.push_back(c.angle);
    }
    if (!haveVertical || others.empty()) return std::nullopt;
    if (others.size() == 1) {
        const double a = others[0];
        if (angleDiff(a, 0) < horizTol) {
            // Oblique, with only the across direction shown: the page's going-back direction, or 45 degrees.
            double depth = kPi / 4;
            for (const auto& c : page)
                if (angleDiff(c.angle, 0) > 20 * kPi / 180 && angleDiff(c.angle, kPi / 2) > 20 * kPi / 180) {
                    depth = c.angle;
                    break;
                }
            others.push_back(depth);
        } else {
            others.push_back(kPi - a);  // isometric-like: the mirror direction
        }
    }
    const double a0 = others[0], a1 = others[1];
    if (angleDiff(a0, a1) < tol + 3 * kPi / 180) return std::nullopt;
    Axes ax;
    ax.dir[2] = {0, 1};
    const bool h0 = angleDiff(a0, 0) < horizTol, h1 = angleDiff(a1, 0) < horizTol;
    if (h0 || h1) {
        ax.oblique = true;
        ax.dir[0] = dirFromAngle(h0 ? a0 : a1, false);  // across, to the right
        ax.dir[1] = dirFromAngle(h0 ? a1 : a0, true);   // going back, up the page
    } else {
        const Vec2 d0 = dirFromAngle(a0, false), d1 = dirFromAngle(a1, false);
        if ((d0.y < 0) == (d1.y < 0)) return std::nullopt;  // both the same way: not a 3D drawing
        ax.dir[0] = d0.y < 0 ? d0 : d1;  // down to the right
        ax.dir[1] = d0.y < 0 ? d1 : d0;  // up to the right
    }
    return ax;
}

Vec3 unit(int i) { return i == 0 ? Vec3{1, 0, 0} : i == 1 ? Vec3{0, 1, 0} : Vec3{0, 0, 1}; }
double comp(Vec3 p, int i) { return i == 0 ? p.x : i == 1 ? p.y : p.z; }
double& compRef(Vec3& p, int i) { return i == 0 ? p.x : i == 1 ? p.y : p.z; }

// Towards the viewer, for a parallel projection with these page axes (math coordinates).
Vec3 viewDirOf(const std::array<Vec2, 3>& dir, const std::array<double, 3>& k) {
    const Vec3 r1{k[0] * dir[0].x, k[1] * dir[1].x, k[2] * dir[2].x};
    const Vec3 r2{k[0] * dir[0].y, k[1] * dir[1].y, k[2] * dir[2].y};
    Vec3 v = normalized(cross(r1, r2));
    if (v.z < 0) v = -v;  // seen from above
    return v;
}

// Solves d = s * u + t * v (2D).
bool solve2(Vec2 d, Vec2 u, Vec2 v, double& s, double& t) {
    const double det = cross(u, v);
    if (std::fabs(det) < 1e-9) return false;
    s = cross(d, v) / det;
    t = cross(u, d) / det;
    return true;
}

// An extruded outline: `loop` (3D, any orientation) and its copy moved by `offset`.
Solid prismFrom(std::vector<Vec3> loop, Vec3 offset) {
    // Outline normal (Newell); the front face points away from the offset.
    Vec3 n{0, 0, 0};
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const Vec3 a = loop[i], b = loop[(i + 1) % loop.size()];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    if (dot(n, offset) > 0) std::reverse(loop.begin(), loop.end());
    Solid s;
    s.kind = SolidKind::Polyhedron;
    const int m = static_cast<int>(loop.size());
    for (const auto& p : loop) s.vertices.push_back(p);
    for (const auto& p : loop) s.vertices.push_back(p + offset);
    std::vector<int> front, back;
    for (int i = 0; i < m; ++i) front.push_back(i);
    for (int i = m - 1; i >= 0; --i) back.push_back(m + i);
    s.faces.push_back(front);
    s.faces.push_back(back);
    for (int i = 0; i < m; ++i) {
        const int j = (i + 1) % m;
        s.faces.push_back({j, i, m + i, m + j});
    }
    return s;
}

}  // namespace

Vec2 PageAxes::toPage(Vec3 p) const {
    const Vec3 d = p - origin3;
    return origin2 + dir[0] * (d.x * k[0]) + dir[1] * (d.y * k[1]) + dir[2] * (d.z * k[2]);
}

Vec3 PageAxes::viewDir() const {
    std::array<Vec2, 3> m{up(dir[0]), up(dir[1]), up(dir[2])};
    return viewDirOf(m, k);
}

std::string Body3D::name() const {
    switch (kind) {
        case BodyKind::Box: return "box";
        case BodyKind::Extrusion: return "extrusion";
        case BodyKind::Cylinder: return "cylinder";
    }
    return "solid";
}

namespace {

struct Group {
    std::vector<Seg> segs;
    std::vector<Ell> ells;
    std::set<StrokeId> strokes;
};

std::optional<Body3D> readCylinder(const Group& g, const Ell& e, const Interpret3DOptions& o) {
    // Two side lines, parallel and about as long, starting at the ellipse.
    struct Side {
        Vec2 from, to;  // from the ellipse end
        double len;
    };
    std::vector<Side> sides;
    for (const auto& s : g.segs) {
        const double da = e.f.e.distanceTo(s.a), db = e.f.e.distanceTo(s.b);
        if (std::min(da, db) > o.joinMm) continue;
        sides.push_back(da <= db ? Side{s.a, s.b, s.len()} : Side{s.b, s.a, s.len()});
    }
    const Side* p = nullptr;
    const Side* q = nullptr;
    double best = 1e300;
    for (std::size_t i = 0; i < sides.size(); ++i)
        for (std::size_t j = i + 1; j < sides.size(); ++j) {
            const Vec2 u = normalized(sides[i].to - sides[i].from), v = normalized(sides[j].to - sides[j].from);
            if (dot(u, v) < std::cos(o.axisTolDeg * kPi / 180)) continue;
            const double r = std::min(sides[i].len, sides[j].len) / std::max(sides[i].len, sides[j].len);
            if (r < 0.6) continue;
            // The pair furthest apart (the outline), as long as possible.
            const double score = -distance(sides[i].from, sides[j].from) - 0.1 * (sides[i].len + sides[j].len);
            if (score < best) {
                best = score;
                p = &sides[i];
                q = &sides[j];
            }
        }
    if (!p) return std::nullopt;
    const Vec2 ds = normalized((p->to - p->from) + (q->to - q->from));
    const double hDrawn = 0.5 * (p->len + q->len);
    // Which axis it runs along: vertical is Z; otherwise by the page's axes.
    int axis = 2;
    if (angleDiff(angleOf(ds), kPi / 2) > 15 * kPi / 180)
        axis = angleDiff(angleOf(ds), 0) < 15 * kPi / 180 ? 0 : (ds.y * ds.x < 0 ? 0 : 1);
    double r = e.f.e.a;  // a circle seen at a slant: its width is the diameter
    double h = hDrawn;
    Vec3 ea = unit(axis);
    const bool fromView = o.view && o.view->usable();
    if (fromView) {
        // The world axis whose direction on the page the sides follow.
        double bestDot = -1;
        for (int i = 0; i < 3; ++i) {
            const double c = std::fabs(dot(ds, up(o.view->dir[static_cast<std::size_t>(i)])));
            if (c > bestDot) {
                bestDot = c;
                axis = i;
            }
        }
        // The solid runs from the far end towards the ellipse: -ds on the page.
        const double sgn = dot(ds * -1.0, up(o.view->dir[static_cast<std::size_t>(axis)])) >= 0 ? 1.0 : -1.0;
        ea = unit(axis) * sgn;
        h = hDrawn / std::max(o.view->k[static_cast<std::size_t>(axis)], 1e-6);
        if (o.snapMm > 0) {
            r = std::max(o.snapMm, std::round(r / o.snapMm) * o.snapMm);
            h = std::max(o.snapMm, std::round(h / o.snapMm) * o.snapMm);
        }
    }
    Body3D b;
    b.kind = BodyKind::Cylinder;
    b.fromView = fromView;
    // The visible end is the ellipse; the solid runs from the far end towards it.
    b.solid = Solid::cylinder(Vec3{0, 0, 0}, ea, r, h);
    // Page axes: the ellipse's centre is the visible end's centre.
    PageAxes pa;
    pa.origin3 = ea * h;
    pa.origin2 = up(e.f.e.centre);
    pa.dir = {Vec2{0.866, 0.5}, Vec2{0.866, -0.5}, Vec2{0, -1}};
    pa.dir[axis] = up(ds * -1.0);  // from the far end towards the ellipse
    if (fromView) {
        pa.dir = o.view->dir;
        pa.k = o.view->k;
    }
    b.axes = pa;
    // Back on the page, drawn from the ellipse itself.
    const Ellipse2 top = e.f.e;
    Ellipse2 bottom = top;
    bottom.centre = top.centre + ds * hDrawn;
    const int n = 64;
    for (int i = 0; i < n; ++i) {
        const double t0 = 2 * kPi * i / n, t1 = 2 * kPi * (i + 1) / n;
        b.visible.push_back({up(top.pointAt(t0)), up(top.pointAt(t1))});
        const Vec2 m = bottom.pointAt(0.5 * (t0 + t1));
        const bool front = dot(m - bottom.centre, ds) > 0;  // the near half of the far end
        (front ? b.visible : b.hidden).push_back({up(bottom.pointAt(t0)), up(bottom.pointAt(t1))});
    }
    // The outline: where lines along the axis just touch the ends.
    const Vec2 perpDir = normalized(Vec2{-ds.y, ds.x});
    double tBest = 0, tWorst = 0, hi = -1e300, lo = 1e300;
    for (int i = 0; i < 360; ++i) {
        const double t = 2 * kPi * i / 360;
        const double c = dot(top.pointAt(t) - top.centre, perpDir);
        if (c > hi) { hi = c; tBest = t; }
        if (c < lo) { lo = c; tWorst = t; }
    }
    for (double t : {tBest, tWorst})
        b.visible.push_back({up(top.pointAt(t)), up(top.pointAt(t) + ds * hDrawn)});
    b.strokes.assign(g.strokes.begin(), g.strokes.end());
    return b;
}

std::optional<Body3D> readExtrusion(Group g, const std::vector<Cluster>& page, const Interpret3DOptions& o,
                                    bool cabinet) {
    const double tol = o.axisTolDeg * kPi / 180;
    // Against the view the ink was drawn in, if the edges follow its axes.
    bool fromView = false;
    std::optional<Axes> axesOpt;
    if (o.view && o.view->usable() && !cabinet) {
        Axes va;
        for (std::size_t i = 0; i < 3; ++i) {
            va.dir[i] = up(o.view->dir[i]);
            va.k[i] = o.view->k[i];
        }
        double total = 0, along = 0;
        for (const auto& sg : g.segs) {
            total += sg.len();
            for (int i = 0; i < 3; ++i)
                if (angleDiff(angleOf(sg.b - sg.a), angleOf(va.dir[static_cast<std::size_t>(i)])) < tol) {
                    along += sg.len();
                    break;
                }
        }
        if (total > 0 && along >= 0.6 * total) {
            axesOpt = va;
            fromView = true;
        }
    }
    if (!axesOpt) axesOpt = findAxes(g.segs, page, tol);
    DBG3("group: %zu segs, axes %s\n", g.segs.size(), axesOpt ? "ok" : "none");
    for (const auto& sg : g.segs) DBG3("   seg (%.0f,%.0f)-(%.0f,%.0f) ang %.0f\n", sg.a.x, -sg.a.y, sg.b.x, -sg.b.y, angleOf(sg.b - sg.a) * 180 / kPi);
    if (!axesOpt) return std::nullopt;
    Axes ax = *axesOpt;
    if (cabinet) {
        if (!ax.oblique) return std::nullopt;
        ax.k[1] = 0.5;
    }
    // Corners.
    std::vector<Vec2> vpos;
    std::vector<int> vcount;
    auto vertexFor = [&](Vec2 p) {
        int best = -1;
        double bd = fromView ? std::min(o.joinMm, 3.5) : o.joinMm;  // against the view, corners are found where lines meet: join less
        for (std::size_t i = 0; i < vpos.size(); ++i) {
            const double d = distance(vpos[i], p);
            if (d <= bd) {
                bd = d;
                best = static_cast<int>(i);
            }
        }
        if (best < 0) {
            vpos.push_back(p);
            vcount.push_back(1);
            return static_cast<int>(vpos.size()) - 1;
        }
        vpos[best] = (vpos[best] * vcount[best] + p) / (vcount[best] + 1.0);
        ++vcount[best];
        return best;
    };
    for (auto& s : g.segs) {
        s.va = vertexFor(s.a);
        s.vb = vertexFor(s.b);
    }
    std::vector<Seg> edges;
    for (auto& s : g.segs) {
        if (s.va == s.vb) continue;
        // Its axis, if it runs along one.
        const double a = angleOf(s.b - s.a);
        double bd = tol;
        for (int i = 0; i < 3; ++i) {
            const double d = angleDiff(a, angleOf(ax.dir[i])) - (i == 2 ? 3 * kPi / 180 : 0.0);  // upright: a little looser
            if (d < bd) {
                bd = d;
                s.axis = i;
            }
        }
        // Two edges between the same corners (overdrawn): keep one.
        bool dup = false;
        for (const auto& e : edges)
            dup = dup || (std::min(e.va, e.vb) == std::min(s.va, s.vb) && std::max(e.va, e.vb) == std::max(s.va, s.vb));
        if (!dup) edges.push_back(s);
    }
    // An edge drawn in two pieces (a corner that's only a kink along one
    // axis) is one edge.
    for (bool merged = true; merged;) {
        merged = false;
        for (int v = 0; v < static_cast<int>(vpos.size()) && !merged; ++v) {
            std::vector<std::size_t> at;
            for (std::size_t i = 0; i < edges.size(); ++i)
                if (edges[i].va == v || edges[i].vb == v) at.push_back(i);
            if (at.size() != 2) continue;
            Seg& e1 = edges[at[0]];
            const Seg& e2 = edges[at[1]];
            const int a1 = e1.va == v ? e1.vb : e1.va, b2 = e2.va == v ? e2.vb : e2.va;
            if (a1 == b2 || dot(vpos[v] - vpos[a1], vpos[b2] - vpos[v]) <= 0) continue;
            if (e1.axis < 0 || e1.axis != e2.axis) {
                // A wobble: two pieces, at least one off any axis, whose
                // chord runs along an axis.
                if (e1.axis >= 0 && e2.axis >= 0) continue;
                if (distancePointSegment(vpos[v], vpos[a1], vpos[b2]) > 0.6 * o.joinMm) continue;  // a real corner
                const double ca = angleOf(vpos[b2] - vpos[a1]);
                int chordAxis = -1;
                for (int i = 0; i < 3; ++i)
                    if (angleDiff(ca, angleOf(ax.dir[i])) < tol) chordAxis = i;
                if (chordAxis < 0) continue;
                e1.axis = chordAxis;
            }
            e1.va = a1;
            e1.vb = b2;
            e1.a = vpos[a1];
            e1.b = vpos[b2];
            edges.erase(edges.begin() + static_cast<long>(at[1]));
            merged = true;
        }
    }
    // Against the view: each corner where its edges' lines meet (least
    // squares), rather than the average of their ends, so overshoots and
    // gaps at corners don't change the sizes.
    if (fromView) {
        for (int v = 0; v < static_cast<int>(vpos.size()); ++v) {
            double m00 = 0, m01 = 0, m11 = 0, r0 = 0, r1 = 0;
            int count = 0;
            for (const auto& e : edges) {
                if (e.va != v && e.vb != v) continue;
                const Vec2 d = normalized(e.b - e.a);
                if (length(d) < 0.5) continue;
                // (I - d d^T) (x - a) = 0
                const double a00 = 1 - d.x * d.x, a01 = -d.x * d.y, a11 = 1 - d.y * d.y;
                m00 += a00;
                m01 += a01;
                m11 += a11;
                r0 += a00 * e.a.x + a01 * e.a.y;
                r1 += a01 * e.a.x + a11 * e.a.y;
                ++count;
            }
            const double det = m00 * m11 - m01 * m01;
            if (count < 2 || std::fabs(det) < 0.05 * count * count) continue;  // one edge, or all parallel
            const Vec2 x{(r0 * m11 - r1 * m01) / det, (m00 * r1 - m01 * r0) / det};
            if (distance(x, vpos[v]) < 2 * o.joinMm) vpos[v] = x;
        }
    }
    const int nv = static_cast<int>(vpos.size());
    DBG3("  axes X %.0f Y %.0f oblique %d; %d corners, %zu edges\n", angleOf(ax.dir[0]) * 180 / kPi, angleOf(ax.dir[1]) * 180 / kPi, ax.oblique, nv, edges.size());
    for (const auto& e : edges) DBG3("   edge %d-%d axis %d\n", e.va, e.vb, e.axis);
    if (nv < 4) return std::nullopt;
    // 3D corners from the axis edges: breadth first from the best-connected
    // corner, then averaged over all the edges (least squares by relaxation).
    std::vector<std::vector<std::pair<int, const Seg*>>> adj(nv);
    for (const auto& e : edges)
        if (e.axis >= 0) {
            adj[e.va].push_back({e.vb, &e});
            adj[e.vb].push_back({e.va, &e});
        }
    auto delta = [&](const Seg& e, int from) {  // 3D step along the edge from corner `from`
        const Vec2 d = (from == e.va ? vpos[e.vb] - vpos[e.va] : vpos[e.va] - vpos[e.vb]);
        return unit(e.axis) * (dot(d, ax.dir[e.axis]) / ax.k[e.axis]);
    };
    // The largest group joined by axis edges.
    std::vector<int> group(nv, -1);
    int bestComp = -1, bestSize = 0, compCount = 0;
    for (int s = 0; s < nv; ++s) {
        if (group[s] >= 0) continue;
        std::vector<int> st{s};
        group[s] = compCount;
        int size = 0;
        while (!st.empty()) {
            const int v = st.back();
            st.pop_back();
            ++size;
            for (auto [w, e] : adj[v])
                if (group[w] < 0) {
                    group[w] = compCount;
                    st.push_back(w);
                }
        }
        if (size > bestSize) {
            bestSize = size;
            bestComp = compCount;
        }
        ++compCount;
    }
    DBG3("  axis component size %d\n", bestSize);
    if (bestSize < 3) return std::nullopt;
    int root = -1;
    for (int v = 0; v < nv; ++v)
        if (group[v] == bestComp && (root < 0 || adj[v].size() > adj[root].size())) root = v;
    std::vector<Vec3> P(nv);
    std::vector<bool> placed(nv, false);
    placed[root] = true;
    std::vector<int> queue{root};
    for (std::size_t qi = 0; qi < queue.size(); ++qi) {
        const int v = queue[qi];
        for (auto [w, e] : adj[v])
            if (!placed[w]) {
                P[w] = P[v] + delta(*e, v);
                placed[w] = true;
                queue.push_back(w);
            }
    }
    for (int it = 0; it < 50; ++it)
        for (int v = 0; v < nv; ++v) {
            if (!placed[v] || v == root || adj[v].empty()) continue;
            Vec3 sum{0, 0, 0};
            for (auto [w, e] : adj[v]) sum += P[w] + delta(*e, w);
            P[v] = sum / static_cast<double>(adj[v].size());
        }
    // The extrusion axis: the one with the most edges whose other edges all
    // lie square to it (in the end faces). Z first on a tie.
    // Candidates are scored by their end face: a closed outline with the
    // most corners (an L shows as six on its end), then the most edges.
    const Vec3 viewAll = fromView ? o.view->toViewer : viewDirOf(ax.dir, ax.k);
    int A = -1, bestCount = 0, bestFace = 0;
    for (int i : {2, 0, 1}) {
        int count = 0;
        for (const auto& e : edges)
            if (e.axis == i && placed[e.va] && placed[e.vb]) ++count;
        if (count < 2) continue;
        bool ok = true;
        for (const auto& e : edges) {
            if (e.axis == i) continue;
            if (placed[e.va] && placed[e.vb] && std::fabs(comp(P[e.va], i) - comp(P[e.vb], i)) > o.joinMm) ok = false;
        }
        if (!ok) continue;
        const double sg = dot(unit(i), viewAll) >= 0 ? 1.0 : -1.0;
        double ext = sg > 0 ? -1e300 : 1e300;
        for (int v = 0; v < nv; ++v)
            if (placed[v]) ext = sg > 0 ? std::max(ext, comp(P[v], i)) : std::min(ext, comp(P[v], i));
        std::set<int> fv;
        for (int v = 0; v < nv; ++v)
            if (placed[v] && std::fabs(comp(P[v], i) - ext) < 0.8 * o.joinMm) fv.insert(v);
        std::map<int, int> deg;
        for (const auto& e : edges)
            if (e.axis != i && fv.count(e.va) && fv.count(e.vb)) {
                ++deg[e.va];
                ++deg[e.vb];
            }
        bool loop = fv.size() >= 3;
        for (int v : fv) loop = loop && deg[v] == 2;
        int sloped = 0;
        for (const auto& e : edges)
            if (e.axis < 0 && fv.count(e.va) && fv.count(e.vb)) ++sloped;
        const int faceScore = loop ? static_cast<int>(fv.size()) - 2 * sloped + 100 : 0;
        DBG3("   candidate %d: %d edges, face %zu corners, loop %d\n", i, count, fv.size(), loop ? 1 : 0);
        if (faceScore > bestFace || (faceScore == bestFace && count > bestCount)) {
            bestFace = faceScore;
            bestCount = count;
            A = i;
        }
    }
    DBG3("  extrusion axis %d\n", A);
    if (A < 0) return std::nullopt;
    const int U = (A + 1) % 3, V = (A + 2) % 3;
    // Corners met only by sloped edges lie in an end face: lift them there.
    for (bool changed = true; changed;) {
        changed = false;
        for (const auto& e : edges) {
            if (placed[e.va] == placed[e.vb]) continue;
            const int from = placed[e.va] ? e.va : e.vb, to = placed[e.va] ? e.vb : e.va;
            double s = 0, t = 0;
            if (!solve2(vpos[to] - vpos[from], ax.dir[U] * ax.k[U], ax.dir[V] * ax.k[V], s, t)) continue;
            P[to] = P[from] + unit(U) * s + unit(V) * t;
            placed[to] = true;
            changed = true;
        }
    }
    // Read against the view: sizes to a round step from the first corner.
    if (fromView && o.snapMm > 0)
        for (int v = 0; v < nv; ++v)
            if (placed[v]) {
                const Vec3 d = P[v] - P[root];
                P[v] = P[root] + Vec3{std::round(d.x / o.snapMm) * o.snapMm, std::round(d.y / o.snapMm) * o.snapMm,
                                      std::round(d.z / o.snapMm) * o.snapMm};
            }
    // The end face you see.
    const Vec3 view = fromView ? o.view->toViewer : viewDirOf(ax.dir, ax.k);
    const double sgn = dot(unit(A), view) >= 0 ? 1.0 : -1.0;
    double lo = 1e300, hi = -1e300;
    for (int v = 0; v < nv; ++v)
        if (placed[v]) {
            lo = std::min(lo, comp(P[v], A));
            hi = std::max(hi, comp(P[v], A));
        }
    const double depth = hi - lo;
    if (depth < 1.0) return std::nullopt;  // flat: not a 3D drawing
    const double end = sgn > 0 ? hi : lo;
    std::vector<int> face;
    for (int v = 0; v < nv; ++v)
        if (placed[v] && std::fabs(comp(P[v], A) - end) < 0.8 * o.joinMm) face.push_back(v);
    DBG3("  depth %.1f, end face %zu corners\n", depth, face.size());
    if (face.size() < 3) return std::nullopt;
    // Its outline in order: round the edges between its corners if they make
    // a loop, else round the middle.
    std::set<int> inFace(face.begin(), face.end());
    std::map<int, std::vector<int>> fadj;
    for (const auto& e : edges)
        if (inFace.count(e.va) && inFace.count(e.vb) && e.axis != A) {
            fadj[e.va].push_back(e.vb);
            fadj[e.vb].push_back(e.va);
        }
    std::vector<int> loop;
    bool isLoop = true;
    for (int v : face) isLoop = isLoop && fadj[v].size() == 2;
    if (isLoop) {
        int prev = -1, cur = face.front();
        do {
            loop.push_back(cur);
            const int nxt = fadj[cur][0] != prev ? fadj[cur][0] : fadj[cur][1];
            prev = cur;
            cur = nxt;
        } while (cur != face.front() && loop.size() <= face.size());
        if (loop.size() != face.size()) isLoop = false;
    }
    if (!isLoop) {
        Vec3 c{0, 0, 0};
        for (int v : face) c += P[v];
        c = c / static_cast<double>(face.size());
        loop = face;
        std::sort(loop.begin(), loop.end(), [&](int x, int y) {
            return std::atan2(comp(P[x], V) - comp(c, V), comp(P[x], U) - comp(c, U)) <
                   std::atan2(comp(P[y], V) - comp(c, V), comp(P[y], U) - comp(c, U));
        });
    }
    std::vector<Vec3> outline;
    for (int v : loop) {
        Vec3 p = P[v];
        if (A == 0) p.x = end;
        if (A == 1) p.y = end;
        if (A == 2) p.z = end;
        outline.push_back(p);
    }
    Body3D b;
    bool allAxis = true;
    for (const auto& e : edges) allAxis = allAxis && e.axis >= 0;
    // A box: four corners, square in its face (allowing for wobble).
    bool square = outline.size() == 4;
    for (std::size_t i = 0; square && i < 4; ++i) {
        const Vec3 p0 = outline[(i + 3) % 4], p1 = outline[i], p2 = outline[(i + 1) % 4];
        const double c = dot(normalized(p0 - p1), normalized(p2 - p1));
        square = std::fabs(c) < std::sin(15 * kPi / 180);
    }
    b.kind = (square || (outline.size() == 4 && allAxis)) ? BodyKind::Box : BodyKind::Extrusion;
    b.solid = prismFrom(outline, unit(A) * (-sgn * depth));
    b.fromView = fromView;
    b.outline = outline;
    b.extrude = unit(A) * (-sgn * depth);
    // Page axes for drawing it back: the root corner is where it was drawn.
    PageAxes pa;
    pa.origin2 = up(vpos[root]);
    pa.origin3 = P[root];
    pa.dir = {up(ax.dir[0]), up(ax.dir[1]), up(ax.dir[2])};
    pa.k = ax.k;
    pa.oblique = ax.oblique;
    b.axes = pa;
    // Edges back on the page: seen if a face beside them faces the viewer.
    std::map<std::pair<int, int>, std::vector<Vec3>> edgeFaces;
    for (const auto& f : b.solid.faces) {
        Vec3 n{0, 0, 0};
        for (std::size_t i = 0; i < f.size(); ++i) {
            const Vec3 p = b.solid.vertices[f[i]], q = b.solid.vertices[f[(i + 1) % f.size()]];
            n.x += (p.y - q.y) * (p.z + q.z);
            n.y += (p.z - q.z) * (p.x + q.x);
            n.z += (p.x - q.x) * (p.y + q.y);
        }
        for (std::size_t i = 0; i < f.size(); ++i) {
            const int x = f[i], y = f[(i + 1) % f.size()];
            edgeFaces[{std::min(x, y), std::max(x, y)}].push_back(normalized(n));
        }
    }
    for (const auto& [key, normals] : edgeFaces) {
        bool seen = false;
        for (const auto& n : normals) seen = seen || dot(n, view) > 1e-6;
        const std::array<Vec2, 2> seg{pa.toPage(b.solid.vertices[key.first]), pa.toPage(b.solid.vertices[key.second])};
        (seen ? b.visible : b.hidden).push_back(seg);
    }
    b.strokes.assign(g.strokes.begin(), g.strokes.end());
    return b;
}

}  // namespace

std::vector<Body3D> interpret3D(const std::vector<Stroke>& strokes, const Interpret3DOptions& o, bool cabinet,
                                std::string* note) {
    // 1. Strokes into straight edges and ellipses.
    std::vector<Seg> segs;
    std::vector<Ell> ells;
    for (const auto& s : strokes) {
        if (s.points.size() < 2) continue;
        double len = 0;
        for (std::size_t i = 1; i < s.points.size(); ++i) len += distance(s.points[i].pos, s.points[i - 1].pos);
        if (len < o.minEdgeMm) continue;  // a tap or a speck
        std::vector<Vec2> pts;
        for (const auto& p : s.points) pts.push_back(up(p.pos));
        Rect bb;
        for (const auto& p : s.points) bb.add(p.pos);
        const double diag = std::hypot(bb.width(), bb.height());
        const StrokeFit f = fitStroke(s, o.fit);
        bool curved = false;
        for (const auto& p : f.primitives) curved = curved || p.kind != PrimitiveKind::Line;
        const bool closedish = distance(pts.front(), pts.back()) < 0.25 * diag;
        auto goodEllipse = [&](const EllipseFit& ef, double size) {
            return ef.rms <= std::max(0.8, 0.035 * ef.e.a) && ef.e.b > 0.08 * ef.e.a && ef.e.a < 1.5 * size &&
                   ef.sweep > 1.2 * kPi;
        };
        // How well the 2D pieces follow (part of) the ink, to compare with an ellipse.
        auto piecesRms = [&](std::size_t from, std::size_t to, std::size_t k0, std::size_t k1) {
            std::vector<std::vector<Vec2>> polys;
            for (std::size_t k = k0; k <= k1 && k < f.primitives.size(); ++k) {
                std::vector<Vec2> pl;
                for (Vec2 v : toPolyline(f.primitives[k], 0.5)) pl.push_back(up(v));
                polys.push_back(pl);
            }
            double sum = 0;
            for (std::size_t i = from; i <= to; ++i) {
                double best = 1e300;
                for (const auto& pl : polys)
                    for (std::size_t j = 0; j + 1 < pl.size(); ++j) best = std::min(best, distancePointSegment(pts[i], pl[j], pl[j + 1]));
                sum += best < 1e299 ? best * best : 0.0;
            }
            return std::sqrt(sum / static_cast<double>(to - from + 1));
        };
        const double fitRms = f.primitives.empty() ? 1e9 : piecesRms(0, pts.size() - 1, 0, f.primitives.size() - 1);
        if (pts.size() >= 8 && (curved || closedish || f.primitives.size() >= 3)) {
            auto efDbg = fitEllipse(pts);
            if (efDbg) DBG3("stroke %llu: ellipse rms %.2f a %.1f b %.1f sweep %.2f fitRms %.2f curved %d\n", (unsigned long long)s.id, efDbg->rms, efDbg->e.a, efDbg->e.b, efDbg->sweep, fitRms, curved ? 1 : 0);
            if (auto ef = efDbg; ef && goodEllipse(*ef, diag) && ef->rms < (curved ? 1.0 : 0.7) * fitRms) {
                ells.push_back({*ef, s.id});
                continue;
            }
        }
        // An ellipse drawn on into lines in the same stroke (a cylinder's end
        // and its side): the run of curved pieces, fitted on its own.
        std::vector<bool> used(f.primitives.size(), false);
        auto nearestIdx = [&](Vec2 q) {
            std::size_t best = 0;
            double bd = 1e300;
            for (std::size_t i = 0; i < s.points.size(); ++i) {
                const double d = distance(s.points[i].pos, q);
                if (d < bd) {
                    bd = d;
                    best = i;
                }
            }
            return best;
        };
        if (f.primitives.size() >= 3) {
            // The first (or last) few pieces going round as an ellipse: a
            // cylinder's end drawn on into its side.
            const std::size_t m = f.primitives.size();
            bool found = false;
            for (int side = 0; side < 2 && !found; ++side)
                for (std::size_t run = m - 1; run >= 2 && !found; --run) {
                    const std::size_t k0 = side == 0 ? 0 : m - run, k1 = side == 0 ? run - 1 : m - 1;
                    const std::size_t i0 = side == 0 ? 0 : nearestIdx(f.primitives[k0].a);
                    const std::size_t i1 = side == 0 ? nearestIdx(f.primitives[k1].b) : pts.size() - 1;
                    if (i1 < i0 + 10) continue;
                    std::vector<Vec2> part(pts.begin() + static_cast<long>(i0), pts.begin() + static_cast<long>(i1) + 1);
                    Rect pbb;
                    for (Vec2 v : part) pbb.add(v);
                    auto ef = fitEllipse(part);
                    if (!ef || ef->sweep < 1.6 * kPi || !goodEllipse(*ef, std::hypot(pbb.width(), pbb.height()))) continue;
                    if (ef->rms >= 0.7 * piecesRms(i0, i1, k0, k1)) continue;
                    ells.push_back({*ef, s.id});
                    for (std::size_t k = k0; k <= k1; ++k) used[k] = true;
                    found = true;
                }
            if (found) curved = false;  // done with this stroke's curves
        }
        if (curved) {
            auto nearestIndex = [&](Vec2 q) {
                std::size_t best = 0;
                double bd = 1e300;
                for (std::size_t i = 0; i < s.points.size(); ++i) {
                    const double d = distance(s.points[i].pos, q);
                    if (d < bd) {
                        bd = d;
                        best = i;
                    }
                }
                return best;
            };
            for (std::size_t i = 0; i < f.primitives.size();) {
                if (f.primitives[i].kind == PrimitiveKind::Line) {
                    ++i;
                    continue;
                }
                std::size_t j = i;
                while (j + 1 < f.primitives.size() && f.primitives[j + 1].kind != PrimitiveKind::Line) ++j;
                std::size_t i0 = nearestIndex(f.primitives[i].a), i1 = nearestIndex(f.primitives[j].b);
                if (f.primitives[i].kind == PrimitiveKind::Circle) {
                    i0 = 0;
                    i1 = s.points.size() - 1;
                }
                if (i1 > i0 + 8) {
                    std::vector<Vec2> part(pts.begin() + static_cast<long>(i0), pts.begin() + static_cast<long>(i1) + 1);
                    Rect pbb;
                    for (Vec2 v : part) pbb.add(v);
                    if (auto ef = fitEllipse(part); ef && goodEllipse(*ef, std::hypot(pbb.width(), pbb.height()))) {
                        ells.push_back({*ef, s.id});
                        for (std::size_t k = i; k <= j; ++k) used[k] = true;
                    }
                }
                i = j + 1;
            }
        }
        for (std::size_t k = 0; k < f.primitives.size(); ++k) {
            const auto& p = f.primitives[k];
            if (used[k] || !p.hasEnds()) continue;
            Seg sg;
            sg.a = up(p.a);
            sg.b = up(p.b);
            sg.stroke = s.id;
            if (sg.len() >= o.minEdgeMm) segs.push_back(sg);
        }
    }
    // 2. Objects: what touches what.
    const std::size_t n = segs.size() + ells.size();
    std::vector<std::size_t> parent(n);
    std::iota(parent.begin(), parent.end(), 0);
    std::function<std::size_t(std::size_t)> root = [&](std::size_t x) {
        return parent[x] == x ? x : parent[x] = root(parent[x]);
    };
    auto join = [&](std::size_t x, std::size_t y) { parent[root(x)] = root(y); };
    for (std::size_t i = 0; i < segs.size(); ++i)
        for (std::size_t j = i + 1; j < segs.size(); ++j) {
            const Seg &p = segs[i], &q = segs[j];
            const double d = std::min({distance(p.a, q.a), distance(p.a, q.b), distance(p.b, q.a), distance(p.b, q.b)});
            if (d <= o.joinMm || p.stroke == q.stroke) join(i, j);
        }
    for (std::size_t k = 0; k < ells.size(); ++k)
        for (std::size_t i = 0; i < segs.size(); ++i)
            if (std::min(ells[k].f.e.distanceTo(segs[i].a), ells[k].f.e.distanceTo(segs[i].b)) <= o.joinMm)
                join(segs.size() + k, i);
    std::map<std::size_t, Group> groups;
    for (std::size_t i = 0; i < segs.size(); ++i) {
        Group& g = groups[root(i)];
        g.segs.push_back(segs[i]);
        g.strokes.insert(segs[i].stroke);
    }
    for (std::size_t k = 0; k < ells.size(); ++k) {
        Group& g = groups[root(segs.size() + k)];
        g.ells.push_back(ells[k]);
        g.strokes.insert(ells[k].stroke);
    }
    const auto page = clusterAngles(segs, o.axisTolDeg * kPi / 180);
    // 3. Each object read on its own.
    std::vector<Body3D> out;
    std::vector<Rect> outPage;            // each body's drawing on the page
    std::vector<const Group*> leftovers;  // what made no body (holes drawn on a face?)
    for (auto& [key, g] : groups) {
        std::optional<Body3D> b;
        for (const auto& e : g.ells)
            if (!b && e.f.closed) b = readCylinder(g, e, o);
        if (!b && g.segs.size() >= 3) {
            b = readExtrusion(g, page, o, cabinet);
            if (b) b->holes = static_cast<int>(g.ells.size());
        }
        if (!b) {
            leftovers.push_back(&g);
            continue;
        }
        // Placed in the world where it was drawn (page x across, page up as -y), on the ground.
        Rect pb;
        for (const auto& s : g.segs) {
            pb.add({s.a.x, -s.a.y});
            pb.add({s.b.x, -s.b.y});
        }
        for (const auto& e : g.ells) {
            pb.add({e.f.e.centre.x - e.f.e.a, -e.f.e.centre.y - e.f.e.a});
            pb.add({e.f.e.centre.x + e.f.e.a, -e.f.e.centre.y + e.f.e.a});
        }
        const Box3 sb = b->solid.bounds();
        Vec3 shift{0.5 * (pb.minX + pb.maxX) - sb.centre().x, -0.5 * (pb.minY + pb.maxY) - sb.centre().y, -sb.min.z};
        // Read against the view: where it was drawn, on the ink's plane.
        if (b->fromView) shift = o.view->plane.sketchToWorld(b->axes.origin2) - b->axes.origin3;
        for (auto& v : b->outline) v += shift;
        for (auto& v : b->solid.vertices) v += shift;
        b->solid.base += shift;
        b->worldShift = shift;
        b->labelAt = {0.5 * (pb.minX + pb.maxX), pb.minY - 5.0};
        out.push_back(std::move(*b));
        outPage.push_back(pb);
    }
    // A small closed shape drawn inside a body's outline (an ellipse, or one
    // drawn as a few lines) is a hole or a boss on it: noted with the body.
    for (const Group* g : leftovers) {
        Rect lb;
        for (const auto& sg : g->segs) {
            lb.add({sg.a.x, -sg.a.y});
            lb.add({sg.b.x, -sg.b.y});
        }
        for (const auto& e : g->ells) {
            lb.add({e.f.e.centre.x - e.f.e.a, -e.f.e.centre.y - e.f.e.b});
            lb.add({e.f.e.centre.x + e.f.e.a, -e.f.e.centre.y + e.f.e.b});
        }
        if (lb.empty()) continue;
        const Vec2 c{0.5 * (lb.minX + lb.maxX), 0.5 * (lb.minY + lb.maxY)};
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Rect& pb = outPage[i];
            if (out[i].kind == BodyKind::Cylinder || c.x < pb.minX || c.x > pb.maxX || c.y < pb.minY || c.y > pb.maxY) continue;
            if (lb.width() > 0.8 * pb.width() || lb.height() > 0.8 * pb.height()) continue;
            ++out[i].holes;
            out[i].strokes.insert(out[i].strokes.end(), g->strokes.begin(), g->strokes.end());
            break;
        }
    }
    if (note) {
        int viewed = 0;
        for (const auto& b : out) viewed += b.fromView ? 1 : 0;
        if (!o.view) note->clear();
        else if (!o.view->usable())
            *note = "the view looks (nearly) straight along an axis, or two axes look the same way on the screen: turn the "
                    "view so X, Y and Z all show (read as an isometric drawing instead)";
        else if (viewed == static_cast<int>(out.size()))
            *note = out.empty() ? "" : "read against the view's X, Y and Z";
        else
            *note = "some edges don't follow the view's axes: those were read as an isometric or oblique drawing";
    }
    return out;
}

std::vector<WireEdge> wireframe(const Solid& s, Vec3 toViewer, int segments) {
    std::vector<WireEdge> out;
    if (s.kind == SolidKind::Cylinder) {
        const Vec3 a = normalized(s.axis);
        const Vec3 u = anyPerpendicular(a), v = cross(a, u);
        for (int end = 0; end < 2; ++end) {
            const Vec3 c = end == 0 ? s.base : s.base + a * s.height;
            const Vec3 capN = end == 0 ? -a : a;
            const bool capSeen = dot(capN, toViewer) > 0;
            // The circle in runs of seen and hidden points.
            WireEdge run;
            for (int i = 0; i <= segments; ++i) {
                const double t = 2 * kPi * i / segments;
                const Vec3 radial = u * std::cos(t) + v * std::sin(t);
                const bool seen = capSeen || dot(radial, toViewer) > 0;
                const Vec3 p = c + radial * s.radius;
                if (!run.pts.empty() && seen != run.visible) {
                    run.pts.push_back(p);
                    out.push_back(run);
                    run = WireEdge{};
                }
                if (run.pts.empty()) run.visible = seen;
                run.pts.push_back(p);
            }
            if (run.pts.size() >= 2) out.push_back(run);
        }
        Vec3 side = cross(a, toViewer);
        if (length(side) > 1e-9) {
            side = normalized(side) * s.radius;
            for (double sg : {1.0, -1.0})
                out.push_back({{s.base + side * sg, s.base + a * s.height + side * sg}, true});
        }
        return out;
    }
    // Polyhedron: an edge is seen when a face beside it faces the viewer.
    std::map<std::pair<int, int>, bool> seen;
    for (const auto& f : s.faces) {
        Vec3 n{0, 0, 0};
        for (std::size_t i = 0; i < f.size(); ++i) {
            const Vec3 p = s.vertices[static_cast<std::size_t>(f[i])], q = s.vertices[static_cast<std::size_t>(f[(i + 1) % f.size()])];
            n.x += (p.y - q.y) * (p.z + q.z);
            n.y += (p.z - q.z) * (p.x + q.x);
            n.z += (p.x - q.x) * (p.y + q.y);
        }
        const bool front = dot(n, toViewer) > 1e-9;
        for (std::size_t i = 0; i < f.size(); ++i) {
            const int x = f[i], y = f[(i + 1) % f.size()];
            auto& e = seen[{std::min(x, y), std::max(x, y)}];
            e = e || front;
        }
    }
    for (const auto& [k, vis] : seen)
        out.push_back({{s.vertices[static_cast<std::size_t>(k.first)], s.vertices[static_cast<std::size_t>(k.second)]}, vis});
    return out;
}

std::vector<std::vector<Vec3>> liftInk(const Body3D& b, const std::vector<Stroke>& strokes, const ViewAxes& view,
                                       double tolMm) {
    std::vector<std::vector<Vec3>> out(strokes.size());
    // The body's edges as seen when drawn: in 3D and on the page.
    std::vector<std::vector<Vec3>> e3;
    for (const auto& w : wireframe(b.solid, view.toViewer, 72)) e3.push_back(w.pts);
    std::vector<std::vector<Vec2>> e2;
    for (const auto& pl : e3) {
        std::vector<Vec2> q;
        for (const Vec3& p : pl) q.push_back(view.plane.worldToSketch(p));
        e2.push_back(std::move(q));
    }
    const Vec3 centre = b.solid.bounds().centre();
    for (std::size_t si = 0; si < strokes.size(); ++si) {
        const Stroke& s = strokes[si];
        if (std::find(b.strokes.begin(), b.strokes.end(), s.id) == b.strokes.end()) continue;
        for (const auto& sp : s.points) {
            const Vec2 q = sp.pos;
            double best = tolMm;
            Vec3 at;
            bool found = false;
            for (std::size_t e = 0; e < e2.size(); ++e)
                for (std::size_t i = 0; i + 1 < e2[e].size(); ++i) {
                    double t = 0;
                    const Vec2 c = closestPointOnSegment(q, e2[e][i], e2[e][i + 1], &t);
                    const double d = distance(c, q);
                    if (d < best) {
                        best = d;
                        // A parallel view keeps proportions along a line: the same t in 3D.
                        at = lerp(e3[e][i], e3[e][i + 1], t);
                        found = true;
                    }
                }
            if (!found) {  // a stray mark: at the body's depth, on its line of sight
                const Vec3 w = view.plane.sketchToWorld(q);
                at = w + view.toViewer * dot(centre - w, view.toViewer);
            }
            out[si].push_back(at);
        }
    }
    return out;
}

ViewAxes viewAxesFor(const Plane& inkPlane) {
    ViewAxes v;
    v.plane = inkPlane;
    v.toViewer = inkPlane.normal;
    const Vec3 yAxis = inkPlane.yAxis();
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 e = unit(static_cast<int>(i));
        const Vec2 d{dot(e, inkPlane.xAxis), -dot(e, yAxis)};  // sketch mm, y down
        v.k[i] = length(d);
        v.dir[i] = v.k[i] > 1e-9 ? d / v.k[i] : Vec2{0, 0};
        if (v.k[i] < v.k[static_cast<std::size_t>(v.shortest)]) v.shortest = static_cast<int>(i);
    }
    // Two axes lying (nearly) along the same line on the page can't be told apart.
    for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t j = i + 1; j < 3; ++j) {
            const double c = std::fabs(dot(v.dir[i], v.dir[j]));
            v.closestAngleDeg = std::min(v.closestAngleDeg, std::acos(std::min(1.0, c)) * 180 / kPi);
        }
    return v;
}

namespace {

// One way to make a body: a profile (world points; a cylinder's centre) and
// the step from it to the other end.
struct Prism {
    std::vector<Vec3> outline;
    Vec3 centre;
    Vec3 extrude;
    int axis = -1;  // the world axis it runs along, if any
};

std::string formatOffset(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f", std::fabs(v));
    std::string t = buf;
    while (!t.empty() && t.back() == '0') t.pop_back();
    if (!t.empty() && t.back() == '.') t.pop_back();
    return t;
}

}  // namespace

std::optional<BodyAsFeature> featureFromBody(const Body3D& b, double tol, const std::vector<Plane>& faces) {
    std::vector<Prism> ways;
    double radius = 0;
    auto axisOf = [](Vec3 d) {
        const Vec3 n = normalized(d);
        for (int i = 0; i < 3; ++i)
            if (std::fabs(comp(n, i)) > 0.9999) return i;
        return -1;
    };
    if (b.kind == BodyKind::Cylinder) {
        const Vec3 a = normalized(b.solid.axis);
        if (length(a) < 0.5 || !(b.solid.radius > 0) || !(b.solid.height > 0)) return std::nullopt;
        Prism w;
        w.centre = b.solid.base;
        w.extrude = a * b.solid.height;
        w.axis = axisOf(a);
        ways.push_back(w);
        radius = b.solid.radius;
    } else {
        if (b.outline.size() < 3 || length(b.extrude) < tol) return std::nullopt;
        // A box lined up with the world axes can be made along any of them.
        bool aligned = b.kind == BodyKind::Box && b.solid.vertices.size() == 8;
        Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
        for (const Vec3& v : b.solid.vertices)
            for (int i = 0; i < 3; ++i) {
                compRef(lo, i) = std::min(comp(lo, i), comp(v, i));
                compRef(hi, i) = std::max(comp(hi, i), comp(v, i));
            }
        for (const Vec3& v : b.solid.vertices)
            for (int i = 0; i < 3; ++i)
                aligned = aligned && (std::fabs(comp(v, i) - comp(lo, i)) < tol || std::fabs(comp(v, i) - comp(hi, i)) < tol);
        if (aligned) {
            for (int i : {2, 0, 1}) {  // up first: a box on the ground is sketched on XY
                const int j = (i + 1) % 3, k = (i + 2) % 3;
                auto at = [&](double u, double v) {
                    Vec3 q = lo;
                    compRef(q, j) = u;
                    compRef(q, k) = v;
                    return q;
                };
                Prism w;
                w.outline = {at(comp(lo, j), comp(lo, k)), at(comp(hi, j), comp(lo, k)), at(comp(hi, j), comp(hi, k)),
                             at(comp(lo, j), comp(hi, k))};
                w.extrude = unit(i) * (comp(hi, i) - comp(lo, i));
                w.axis = i;
                ways.push_back(w);
            }
        } else {
            Prism w;
            w.outline = b.outline;
            w.extrude = b.extrude;
            w.axis = axisOf(b.extrude);
            ways.push_back(w);
        }
        for (Prism& w : ways) {
            w.centre = {0, 0, 0};
            for (const Vec3& q : w.outline) w.centre += q;
            w.centre = w.centre / static_cast<double>(w.outline.size());
        }
    }

    // Which way, from which end, on which plane.
    struct Pick {
        const Prism* way = nullptr;
        bool fromEnd = false;  // the sketch is on the far end, extruding back
        Plane plane;
        PlaneId planeId = 0;
        int face = -1;
    };
    std::optional<Pick> pick;
    auto tryPlanes = [&](const std::vector<Plane>& planes, bool origin) {
        for (const Prism& w : ways)
            for (std::size_t pi = 0; pi < planes.size(); ++pi)
                for (int e = 0; e < 2; ++e) {
                    const Plane& pl = planes[pi];
                    const Vec3 run = normalized(e == 0 ? w.extrude : -w.extrude);
                    const Vec3 at = e == 0 ? w.centre : w.centre + w.extrude;
                    if (std::fabs(dot(run, pl.normal)) < 0.9999 || std::fabs(pl.signedDistance(at)) > tol) continue;
                    Pick k;
                    k.way = &w;
                    k.fromEnd = e == 1;
                    k.plane = pl;
                    if (origin) k.planeId = pl.id;
                    else k.face = static_cast<int>(pi);
                    pick = k;
                    return;
                }
    };
    tryPlanes(originPlanes(), true);
    if (!pick) tryPlanes(faces, false);
    if (!pick) {
        // Floating: the nearest parallel origin plane, offset to its lower end.
        const Prism& w = ways.front();
        Pick k;
        k.way = &w;
        const int axis = w.axis >= 0 ? w.axis : 2;
        Plane base;
        for (const Plane& op : originPlanes())
            if (std::fabs(dot(op.normal, unit(axis))) > 0.9999) base = op;
        const Vec3 n = normalized(w.extrude);
        if (w.axis >= 0) {
            // From the end the body runs from along the plane's normal.
            k.fromEnd = dot(n, base.normal) < 0;
            const Vec3 at = k.fromEnd ? w.centre + w.extrude : w.centre;
            const double off = base.signedDistance(at);
            k.plane = Plane::make(0, base.name + " offset " + formatOffset(off) + " mm", base.origin + base.normal * off,
                                  base.normal, base.xAxis);
        } else {
            k.plane = Plane::make(0, "Plane", w.centre, n, std::fabs(n.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0});
        }
        pick = k;
    }

    BodyAsFeature f;
    const Prism& w = *pick->way;
    f.planeId = pick->planeId;
    f.face = pick->face;
    f.plane = pick->plane;
    f.depth = length(w.extrude);
    const Vec3 run = pick->fromEnd ? -w.extrude : w.extrude;
    f.flipped = dot(run, f.plane.normal) < 0;
    const Vec3 shift = pick->fromEnd ? w.extrude : Vec3{0, 0, 0};
    if (b.kind == BodyKind::Cylinder) {
        f.geometry.push_back(Primitive::circle(f.plane.worldToSketch(w.centre + shift), radius));
    } else {
        std::vector<Vec2> pts;
        for (const Vec3& q : w.outline) pts.push_back(f.plane.worldToSketch(q + shift));
        for (std::size_t i = 0; i < pts.size(); ++i) f.geometry.push_back(Primitive::line(pts[i], pts[(i + 1) % pts.size()]));
    }
    f.constraints = outlineConstraints(f.geometry);
    return f;
}

std::vector<Constraint> outlineConstraints(std::vector<Primitive>& g, bool dimension, double joinMm,
                                           ConstraintId firstId, const std::vector<Constraint>& existing) {
    PrimitiveId next = 1;
    for (const auto& p : g) next = std::max(next, p.id + 1);
    for (auto& p : g)
        if (p.id == 0) p.id = next++;
    std::vector<Constraint> out;
    ConstraintId cid = firstId;
    for (const auto& c : existing) cid = std::max(cid, c.id + 1);
    auto add = [&](Constraint c) {
        for (const auto& e : existing)
            if (sameConstraint(e, c)) return;
        for (const auto& e : out)
            if (sameConstraint(e, c)) return;
        c.id = cid++;
        out.push_back(c);
    };
    auto ended = [](const Primitive& p) { return p.kind == PrimitiveKind::Line || p.kind == PrimitiveKind::Arc; };
    // Corners: ends that meet (or nearly) are moved together and joined.
    for (std::size_t i = 0; i < g.size(); ++i) {
        if (!ended(g[i]) || g[i].construction) continue;
        for (std::size_t j = i + 1; j < g.size(); ++j) {
            if (!ended(g[j]) || g[j].construction) continue;
            for (PointRef ri : {PointRef::Start, PointRef::End})
                for (PointRef rj : {PointRef::Start, PointRef::End}) {
                    const Vec2 pi = pointOf(g[i], ri), pj = pointOf(g[j], rj);
                    if (distance(pi, pj) > joinMm) continue;
                    if (distance(pi, pj) > 0) g[j] = withEndAt(g[j], rj, pi);
                    Constraint c;
                    c.type = ConstraintType::Coincident;
                    c.p1 = g[i].id;
                    c.r1 = ri;
                    c.p2 = g[j].id;
                    c.r2 = rj;
                    add(c);
                }
        }
    }
    // Lines along the axes; other square corners.
    const double axisTol = std::sin(0.5 * 3.14159265358979323846 / 180.0);
    std::vector<int> axis(g.size(), 0);  // 1 horizontal, 2 vertical
    for (std::size_t i = 0; i < g.size(); ++i) {
        if (g[i].kind != PrimitiveKind::Line || g[i].construction) continue;
        const Vec2 d = g[i].b - g[i].a;
        const double len = length(d);
        if (len < 1e-9) continue;
        Constraint c;
        c.p1 = g[i].id;
        if (std::fabs(d.y) / len < axisTol) {
            c.type = ConstraintType::Horizontal;
            axis[i] = 1;
        } else if (std::fabs(d.x) / len < axisTol) {
            c.type = ConstraintType::Vertical;
            axis[i] = 2;
        } else {
            continue;
        }
        add(c);
    }
    bool square = true;  // every line horizontal or vertical
    for (std::size_t i = 0; i < g.size(); ++i)
        if (g[i].kind == PrimitiveKind::Line && !g[i].construction && axis[i] == 0) square = false;
    const std::vector<Constraint> joins = out;
    for (const auto& c : joins) {
        if (c.type != ConstraintType::Coincident) continue;
        std::size_t ia = g.size(), ib = g.size();
        for (std::size_t k = 0; k < g.size(); ++k) {
            if (g[k].id == c.p1) ia = k;
            if (g[k].id == c.p2) ib = k;
        }
        if (ia == g.size() || ib == g.size()) continue;
        const Primitive& a = g[ia];
        const Primitive& b = g[ib];
        if (a.kind != PrimitiveKind::Line || b.kind != PrimitiveKind::Line) continue;
        if (axis[ia] != 0 && axis[ib] != 0) continue;  // H and V already square it
        const Vec2 da = normalized(a.b - a.a), db = normalized(b.b - b.a);
        if (std::fabs(dot(da, db)) > axisTol) continue;
        Constraint p;
        p.type = ConstraintType::Perpendicular;
        p.p1 = a.id;
        p.p2 = b.id;
        add(p);
    }
    if (dimension) {
        Vec2 centre{0, 0};
        int n = 0;
        for (const auto& p : g)
            if (ended(p)) {
                centre = centre + p.a + p.b;
                n += 2;
            }
        if (n) centre = centre / static_cast<double>(n);
        // The last line of each direction is left to the closing of the shape.
        std::vector<bool> skip(g.size(), false);
        bool skippedH = false, skippedV = false;
        if (square)
            for (std::size_t k = g.size(); k-- > 0;) {
                if (axis[k] == 1 && !skippedH) skip[k] = skippedH = true;
                if (axis[k] == 2 && !skippedV) skip[k] = skippedV = true;
            }
        for (std::size_t k = 0; k < g.size(); ++k) {
            const Primitive& p = g[k];
            if (p.construction) continue;
            Constraint d;
            d.p1 = p.id;
            d.r1 = PointRef::Whole;
            if (p.kind == PrimitiveKind::Circle) {
                d.type = ConstraintType::Radius;
                d.value = p.radius;
                d.dimOffset = defaultDimensionOffset(p, d.type, p.centre, 6.0);
            } else if (p.kind == PrimitiveKind::Line && square && !skip[k]) {
                d.type = ConstraintType::Distance;
                d.value = length(p.b - p.a);
                d.dimOffset = defaultDimensionOffset(p, d.type, centre, 6.0);
            } else {
                continue;
            }
            add(d);
        }
    }
    return out;
}

bool restBody(Body3D& b, const ViewAxes& view, const std::function<std::optional<double>(const Ray3&)>& hit,
              double snapMm) {
    // The middle of its lowest part.
    Vec3 low;
    if (b.solid.kind == SolidKind::Cylinder) {
        const Vec3 a = normalized(b.solid.axis);
        const Vec3 mid = b.solid.base + a * (0.5 * b.solid.height);
        if (std::fabs(a.z) > 0.99) low = a.z > 0 ? b.solid.base : b.solid.base + a * b.solid.height;
        else low = mid - Vec3{0, 0, b.solid.radius};
    } else {
        if (b.solid.vertices.empty()) return false;
        double zmin = 1e300;
        for (const Vec3& v : b.solid.vertices) zmin = std::min(zmin, v.z);
        Vec3 sum{0, 0, 0};
        int n = 0;
        for (const Vec3& v : b.solid.vertices)
            if (v.z < zmin + 0.01) {
                sum += v;
                ++n;
            }
        low = sum / static_cast<double>(n);
    }
    const Vec2 page = view.plane.worldToSketch(low);
    Ray3 ray;
    ray.origin = view.plane.sketchToWorld(page) + view.toViewer * 1e5;
    ray.dir = -view.toViewer;
    const auto t = hit(ray);
    if (!t) return false;
    const Vec3 h = ray.origin + ray.dir * *t;
    Vec3 shift = view.toViewer * dot(h - low, view.toViewer);
    if (snapMm > 0) {
        const Vec3 at = low + shift;
        const Vec3 snapped{std::round(at.x / snapMm) * snapMm, std::round(at.y / snapMm) * snapMm,
                           std::round(at.z / snapMm) * snapMm};
        shift += snapped - at;
    }
    for (auto& v : b.solid.vertices) v += shift;
    for (auto& v : b.outline) v += shift;
    b.solid.base += shift;
    b.worldShift += shift;
    return true;
}

std::optional<Body3D> cabinetVersion(const std::vector<Stroke>& strokes, const Body3D& b, const Interpret3DOptions& o) {
    if (!b.axes.oblique) return std::nullopt;
    std::vector<Stroke> mine;
    for (const auto& s : strokes)
        if (std::find(b.strokes.begin(), b.strokes.end(), s.id) != b.strokes.end()) mine.push_back(s);
    auto r = interpret3D(mine, o, true);
    if (r.size() != 1) return std::nullopt;
    return r.front();
}

}  // namespace pensketch
