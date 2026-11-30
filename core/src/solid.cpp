#include "pensketch/solid.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace pensketch {

Solid Solid::box(Vec3 a, Vec3 b) {
    const Vec3 lo{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
    const Vec3 hi{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
    return prism({{lo.x, lo.y}, {hi.x, lo.y}, {hi.x, hi.y}, {lo.x, hi.y}}, lo.z, hi.z - lo.z);
}

Solid Solid::prism(const std::vector<Vec2>& outline, double z0, double height) {
    Solid s;
    s.kind = SolidKind::Polyhedron;
    const int n = static_cast<int>(outline.size());
    for (const auto& p : outline) s.vertices.push_back({p.x, p.y, z0});
    for (const auto& p : outline) s.vertices.push_back({p.x, p.y, z0 + height});
    std::vector<int> bottom, top;
    for (int i = n - 1; i >= 0; --i) bottom.push_back(i);  // seen from below: clockwise from above
    for (int i = 0; i < n; ++i) top.push_back(n + i);
    s.faces.push_back(bottom);
    s.faces.push_back(top);
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        s.faces.push_back({i, j, n + j, n + i});
    }
    return s;
}

Solid Solid::cylinder(Vec3 base, Vec3 axis, double radius, double height) {
    Solid s;
    s.kind = SolidKind::Cylinder;
    s.base = base;
    s.axis = normalized(axis);
    s.radius = radius;
    s.height = height;
    return s;
}

Box3 Solid::bounds() const {
    Box3 b;
    if (kind == SolidKind::Polyhedron) {
        for (const auto& v : vertices) b.add(v);
    } else {
        // The two end circles' extents.
        for (const Vec3 c : {base, base + axis * height}) {
            for (int k = 0; k < 3; ++k) {
                Vec3 e{0, 0, 0};
                const double a = k == 0 ? axis.x : k == 1 ? axis.y : axis.z;
                const double r = radius * std::sqrt(std::max(0.0, 1.0 - a * a));
                if (k == 0) e.x = r;
                if (k == 1) e.y = r;
                if (k == 2) e.z = r;
                b.add(c + e);
                b.add(c - e);
            }
        }
    }
    return b;
}

bool Solid::operator==(const Solid& o) const {
    return id == o.id && kind == o.kind && vertices == o.vertices && faces == o.faces && base == o.base &&
           axis == o.axis && radius == o.radius && height == o.height;
}

Mesh tessellate(const Solid& s, int segments) {
    Mesh m;
    if (s.kind == SolidKind::Polyhedron) {
        for (const auto& f : s.faces) {
            if (f.size() < 3) continue;
            Facet fc;
            for (int i : f)
                if (i >= 0 && static_cast<std::size_t>(i) < s.vertices.size()) fc.pts.push_back(s.vertices[i]);
            if (fc.pts.size() < 3) continue;
            // Newell's normal: robust for any planar polygon.
            Vec3 n{0, 0, 0};
            for (std::size_t i = 0; i < fc.pts.size(); ++i) {
                const Vec3 a = fc.pts[i], b = fc.pts[(i + 1) % fc.pts.size()];
                n.x += (a.y - b.y) * (a.z + b.z);
                n.y += (a.z - b.z) * (a.x + b.x);
                n.z += (a.x - b.x) * (a.y + b.y);
            }
            fc.normal = normalized(n);
            fc.edge.assign(fc.pts.size(), -1);  // every polyhedron edge is a crease
            m.facets.push_back(fc);
        }
        return m;
    }
    // Cylinder.
    segments = std::max(segments, 8);
    const Vec3 u = anyPerpendicular(s.axis);
    const Vec3 v = cross(s.axis, u);
    const Vec3 top = s.base + s.axis * s.height;
    std::vector<Vec3> ring0, ring1;
    for (int i = 0; i < segments; ++i) {
        const double a = 2 * kPi * i / segments;
        const Vec3 d = u * std::cos(a) + v * std::sin(a);
        ring0.push_back(s.base + d * s.radius);
        ring1.push_back(top + d * s.radius);
    }
    // Sides: facet i between angles i and i+1; its vertical edges are
    // silhouettes when the neighbour turns away.
    for (int i = 0; i < segments; ++i) {
        const int j = (i + 1) % segments;
        Facet fc;
        fc.pts = {ring0[i], ring0[j], ring1[j], ring1[i]};
        const double a = 2 * kPi * (i + 0.5) / segments;
        fc.normal = u * std::cos(a) + v * std::sin(a);
        // Edges: bottom rim (shown by the cap), right side, top rim, left side.
        fc.edge = {-2, j, -2, (i + segments - 1) % segments};
        m.facets.push_back(fc);
    }
    Facet capTop, capBottom;
    capTop.pts = ring1;
    capTop.normal = s.axis;
    capTop.edge.assign(ring1.size(), -1);
    capBottom.pts.assign(ring0.rbegin(), ring0.rend());
    capBottom.normal = -s.axis;
    capBottom.edge.assign(ring0.size(), -1);
    m.facets.push_back(capTop);
    m.facets.push_back(capBottom);
    return m;
}

namespace {

Vec3 centroid(const Facet& f) {
    Vec3 c{0, 0, 0};
    for (const auto& p : f.pts) c += p;
    return c / static_cast<double>(f.pts.size());
}

bool facesViewer(const Facet& f, const Camera3D& cam) {
    const Vec3 toEye = cam.perspective ? cam.eye() - centroid(f) : -cam.forward();
    return dot(f.normal, toEye) > 1e-9;
}

Color shade(const Color& base, double k) {
    return {static_cast<float>(base.r * k), static_cast<float>(base.g * k), static_cast<float>(base.b * k), base.a};
}

}  // namespace

int drawSolids(Canvas& canvas, const std::vector<Solid>& solids, const Camera3D& cam, const SolidStyle& style) {
    // Painter's algorithm over small pieces: every visible facet is cut into
    // triangles no bigger than about a tenth of the scene, and all of them,
    // from all solids, are drawn far to near, each with its share of the
    // edges. Small pieces keep the order right where solids sit on or beside
    // each other (a boss on a plate) without a depth buffer.
    struct Piece {
        std::array<Vec3, 3> p;
        std::array<bool, 3> edge;  // p[i] to p[i+1] is part of an edge to draw
        Color fill;
        double depth;
    };
    Box3 all;
    for (const auto& s : solids) {
        const Box3 b = s.bounds();
        all.add(b.min);
        all.add(b.max);
    }
    const double maxLen = std::max(all.radius() / 16.0, 1e-3);
    const Vec3 light = normalized(-cam.forward() + cam.up() * 0.7 + cam.right() * 0.35);
    std::vector<Piece> pieces;
    int drawn = 0;
    for (const auto& s : solids) {
        const Mesh mesh = tessellate(s);
        const auto& fs = mesh.facets;
        std::vector<bool> front(fs.size());
        for (std::size_t i = 0; i < fs.size(); ++i) front[i] = facesViewer(fs[i], cam);
        for (std::size_t i = 0; i < fs.size(); ++i) {
            if (!front[i]) continue;
            ++drawn;
            const Facet& f = fs[i];
            const double k = 0.45 + 0.55 * std::max(0.0, dot(f.normal, light));
            const Color col = shade(style.fill, k);
            const std::size_t n = f.pts.size();
            // The face into triangles: a fan from the middle for a convex
            // face, ears clipped off for one with notches (an L).
            std::vector<Piece> tris;
            {
                const Vec3 ax = normalized(f.pts[1] - f.pts[0]);
                const Vec3 ay = cross(f.normal, ax);
                std::vector<Vec2> q;
                for (const auto& p : f.pts) q.push_back({dot(p - f.pts[0], ax), dot(p - f.pts[0], ay)});
                bool convex = true;
                for (std::size_t ci = 0; ci < n && convex; ++ci)
                    convex = cross(q[(ci + 1) % n] - q[ci], q[(ci + 2) % n] - q[(ci + 1) % n]) >= -1e-9;
                auto edgeShown = [&](std::size_t e) {
                    const int flag = f.edge[e];
                    return flag == -1 || (flag >= 0 && static_cast<std::size_t>(flag) < fs.size() && !front[flag]);
                };
                if (convex) {
                    const Vec3 c = centroid(f);
                    for (std::size_t e = 0; e < n; ++e)
                        tris.push_back({{c, f.pts[e], f.pts[(e + 1) % n]}, {false, edgeShown(e), false}, col, 0});
                } else {
                    std::vector<std::size_t> idx(n);
                    for (std::size_t ii = 0; ii < n; ++ii) idx[ii] = ii;
                    auto isBoundary = [&](std::size_t i, std::size_t j) { return (i + 1) % n == j; };
                    int guard = 0;
                    while (idx.size() > 3 && guard++ < 1000) {
                        bool clipped = false;
                        for (std::size_t kk = 0; kk < idx.size() && !clipped; ++kk) {
                            const std::size_t i0 = idx[(kk + idx.size() - 1) % idx.size()], i1 = idx[kk],
                                              i2 = idx[(kk + 1) % idx.size()];
                            if (cross(q[i1] - q[i0], q[i2] - q[i1]) <= 1e-12) continue;  // a notch
                            bool inside = false;
                            for (std::size_t m : idx) {
                                if (m == i0 || m == i1 || m == i2) continue;
                                const double c0 = cross(q[i1] - q[i0], q[m] - q[i0]), c1 = cross(q[i2] - q[i1], q[m] - q[i1]),
                                             c2 = cross(q[i0] - q[i2], q[m] - q[i2]);
                                if (c0 >= 0 && c1 >= 0 && c2 >= 0) inside = true;
                            }
                            if (inside) continue;
                            tris.push_back({{f.pts[i0], f.pts[i1], f.pts[i2]},
                                            {isBoundary(i0, i1) && edgeShown(i0), isBoundary(i1, i2) && edgeShown(i1),
                                             isBoundary(i2, i0) && edgeShown(i2)},
                                            col, 0});
                            idx.erase(idx.begin() + static_cast<long>(kk));
                            clipped = true;
                        }
                        if (!clipped) break;
                    }
                    if (idx.size() == 3)
                        tris.push_back({{f.pts[idx[0]], f.pts[idx[1]], f.pts[idx[2]]},
                                        {isBoundary(idx[0], idx[1]) && edgeShown(idx[0]),
                                         isBoundary(idx[1], idx[2]) && edgeShown(idx[1]),
                                         isBoundary(idx[2], idx[0]) && edgeShown(idx[2])},
                                        col, 0});
                }
            }
            for (const Piece& start : tris) {
                // Split until small.
                std::vector<Piece> stack{start};
                while (!stack.empty()) {
                    Piece t = stack.back();
                    stack.pop_back();
                    const double l = std::max({distance(t.p[0], t.p[1]), distance(t.p[1], t.p[2]), distance(t.p[2], t.p[0])});
                    if (l <= maxLen || pieces.size() > 200000) {
                        Vec3 m = (t.p[0] + t.p[1] + t.p[2]) / 3.0;
                        t.depth = cam.project(m).depth;
                        pieces.push_back(t);
                        continue;
                    }
                    // Four by halving each side; an edge flag goes to the halves on it.
                    const Vec3 a = (t.p[0] + t.p[1]) * 0.5, b = (t.p[1] + t.p[2]) * 0.5, d = (t.p[2] + t.p[0]) * 0.5;
                    stack.push_back({{t.p[0], a, d}, {t.edge[0], false, t.edge[2]}, col, 0});
                    stack.push_back({{a, t.p[1], b}, {t.edge[0], t.edge[1], false}, col, 0});
                    stack.push_back({{d, b, t.p[2]}, {false, t.edge[1], t.edge[2]}, col, 0});
                    stack.push_back({{a, b, d}, {false, false, false}, col, 0});
                }
            }
        }
    }
    // Edges are items of their own, a little nearer than the faces beside
    // them (so those don't paint over them) but still behind anything
    // really in front.
    struct Item {
        double depth;
        int piece;  // >= 0: fill this piece
        Vec3 a, b;  // else: an edge segment
    };
    std::vector<Item> items;
    items.reserve(pieces.size() * 2);
    const double bias = maxLen * 1.5;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const Piece& t = pieces[i];
        items.push_back({t.depth, static_cast<int>(i), {}, {}});
        for (int e = 0; e < 3; ++e)
            if (t.edge[e]) {
                const Vec3 a = t.p[e], b = t.p[(e + 1) % 3];
                items.push_back({cam.project((a + b) * 0.5).depth - bias, -1, a, b});
            }
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& x, const Item& y) { return x.depth > y.depth; });
    for (const auto& it : items) {
        if (it.piece < 0) {
            canvas.strokePolyline({cam.project(it.a).screen, cam.project(it.b).screen}, style.edge, style.edgeWidthPx, false);
            continue;
        }
        const Piece& t = pieces[static_cast<std::size_t>(it.piece)];
        const Vec2 s0 = cam.project(t.p[0]).screen, s1 = cam.project(t.p[1]).screen, s2 = cam.project(t.p[2]).screen;
        canvas.fillPolygon({s0, s1, s2}, t.fill);
        canvas.strokePolyline({s0, s1, s2}, t.fill, 1.0, true);  // close the hairline seams between pieces
    }
    return drawn;
}

void drawGround(Canvas& canvas, const Camera3D& cam, double half, double step, const SolidStyle& style) {
    if (!(step > 0)) return;
    const int n = static_cast<int>(half / step);
    for (int i = -n; i <= n; ++i) {
        const double c = i * step;
        if (i == 0) continue;
        canvas.strokePolyline({cam.project({c, -half, 0}).screen, cam.project({c, half, 0}).screen}, style.grid, 1.0, false);
        canvas.strokePolyline({cam.project({-half, c, 0}).screen, cam.project({half, c, 0}).screen}, style.grid, 1.0, false);
    }
    canvas.strokePolyline({cam.project({-half, 0, 0}).screen, cam.project({half, 0, 0}).screen},
                          Color{0.85f, 0.45f, 0.45f, 1.f}, 1.2, false);
    canvas.strokePolyline({cam.project({0, -half, 0}).screen, cam.project({0, half, 0}).screen},
                          Color{0.40f, 0.70f, 0.40f, 1.f}, 1.2, false);
}

void drawAxisTriad(Canvas& canvas, const Camera3D& cam, Vec2 at, double len) {
    struct A {
        Vec3 d;
        Color c;
        const char* name;
    };
    const A axes[3] = {{{1, 0, 0}, {0.85f, 0.2f, 0.2f, 1.f}, "X"},
                       {{0, 1, 0}, {0.2f, 0.65f, 0.2f, 1.f}, "Y"},
                       {{0, 0, 1}, {0.2f, 0.35f, 0.85f, 1.f}, "Z"}};
    for (const auto& a : axes) {
        const Vec2 tip = at + Vec2{dot(a.d, cam.right()), -dot(a.d, cam.up())} * len;
        canvas.strokePolyline({at, tip}, a.c, 2.0, false);
        canvas.drawLabel(tip, len * 0.16, a.name, Color{1, 1, 1, 1}, a.c);
    }
}

int drawMesh(Canvas& canvas, const std::vector<Vec3>& pos, const std::vector<Vec3>& nrm,
             const std::vector<std::uint32_t>& idx, const Camera3D& cam, const SolidStyle& style) {
    struct Tri {
        std::size_t t;
        double depth;
    };
    std::vector<Tri> tris;
    for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
        double d = 0;
        for (int k = 0; k < 3; ++k) d += cam.project(pos[idx[t + static_cast<std::size_t>(k)]]).depth;
        tris.push_back({t, d});
    }
    std::sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& b) { return a.depth > b.depth; });
    const Vec3 light = normalized(-cam.forward() + cam.up() * 0.7 + cam.right() * 0.35);
    int drawn = 0;
    for (const Tri& tr : tris) {
        std::vector<Vec2> s;
        Vec3 n;
        bool ok = true;
        for (int k = 0; k < 3; ++k) {
            const std::uint32_t i = idx[tr.t + static_cast<std::size_t>(k)];
            const auto p = cam.project(pos[i]);
            if (cam.perspective && p.depth <= 1e-6) ok = false;
            s.push_back(p.screen);
            if (i < nrm.size()) n += nrm[i];
        }
        if (!ok) continue;
        n = normalized(n);
        const double k = 0.45 + 0.55 * std::max(0.0, dot(n, light)) + 0.1 * std::max(0.0, -dot(n, light));
        canvas.fillPolygon(s, shade(style.fill, k));
        ++drawn;
    }
    return drawn;
}

}  // namespace pensketch
