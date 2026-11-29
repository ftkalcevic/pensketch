#include "pensketch/sketch3d.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <cstdio>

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
    const double r = e.f.e.a;  // a circle seen at a slant: its width is the diameter
    Body3D b;
    b.kind = BodyKind::Cylinder;
    // The visible end is the ellipse; the solid runs from the far end towards it.
    const Vec3 ea = unit(axis);
    b.solid = Solid::cylinder(Vec3{0, 0, 0}, ea, r, hDrawn);
    // Page axes: the ellipse's centre is the visible end's centre.
    PageAxes pa;
    pa.origin3 = ea * hDrawn;
    pa.origin2 = up(e.f.e.centre);
    pa.dir = {Vec2{0.866, 0.5}, Vec2{0.866, -0.5}, Vec2{0, -1}};
    pa.dir[axis] = up(ds * -1.0);  // from the far end towards the ellipse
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
    auto axesOpt = findAxes(g.segs, page, tol);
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
        double bd = o.joinMm;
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
    const Vec3 viewAll = viewDirOf(ax.dir, ax.k);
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
    // The end face you see.
    const Vec3 view = viewDirOf(ax.dir, ax.k);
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

std::vector<Body3D> interpret3D(const std::vector<Stroke>& strokes, const Interpret3DOptions& o, bool cabinet) {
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
        const Vec3 shift{0.5 * (pb.minX + pb.maxX) - sb.centre().x, -0.5 * (pb.minY + pb.maxY) - sb.centre().y, -sb.min.z};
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
    return out;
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
