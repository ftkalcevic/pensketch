#include "pensketch/picking.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

namespace {

Vec3 newellNormal(const std::vector<Vec3>& v, const std::vector<int>& f) {
    Vec3 n;
    for (std::size_t i = 0; i < f.size(); ++i) {
        const Vec3 a = v[static_cast<std::size_t>(f[i])];
        const Vec3 b = v[static_cast<std::size_t>(f[(i + 1) % f.size()])];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    return normalized(n);
}

// A level X axis for a plane with this normal (see facePlane).
Vec3 levelX(Vec3 n) {
    if (std::hypot(n.x, n.y) > 1e-6) return normalized(Vec3{-n.y, n.x, 0});
    return {1, 0, 0};
}

std::optional<double> rayPlaneT(const Ray3& r, Vec3 origin, Vec3 n) {
    const double d = dot(r.dir, n);
    if (std::fabs(d) < 1e-12) return std::nullopt;
    const double t = dot(origin - r.origin, n) / d;
    if (t < 0) return std::nullopt;
    return t;
}

}  // namespace

Ray3 pickRay(const Camera3D& cam, Vec2 screenPx) {
    Ray3 r = cam.unproject(screenPx);
    if (!cam.perspective) r.origin = r.origin - r.dir * 1e6;
    return r;
}

std::optional<FaceHit> raySolid(const Ray3& ray, const Solid& s) {
    std::optional<FaceHit> best;
    auto consider = [&](double t, int face, Vec3 n) {
        if (!best || t < best->t) best = FaceHit{t, face, ray.origin + ray.dir * t, n};
    };
    if (s.kind == SolidKind::Polyhedron) {
        for (std::size_t fi = 0; fi < s.faces.size(); ++fi) {
            const auto& f = s.faces[fi];
            if (f.size() < 3) continue;
            const Vec3 n = newellNormal(s.vertices, f);
            const auto t = rayPlaneT(ray, s.vertices[static_cast<std::size_t>(f[0])], n);
            if (!t) continue;
            const Vec3 p = ray.origin + ray.dir * *t;
            bool inside = true;
            for (std::size_t i = 0; i < f.size() && inside; ++i) {
                const Vec3 a = s.vertices[static_cast<std::size_t>(f[i])];
                const Vec3 b = s.vertices[static_cast<std::size_t>(f[(i + 1) % f.size()])];
                inside = dot(cross(b - a, p - a), n) >= -1e-9;
            }
            if (inside) consider(*t, static_cast<int>(fi), n);
        }
        return best;
    }
    // Cylinder: two ends and the round side.
    const Vec3 ax = normalized(s.axis);
    const Vec3 top = s.base + ax * s.height;
    for (int end = 0; end < 2; ++end) {
        const Vec3 c = end == 0 ? s.base : top;
        const Vec3 n = end == 0 ? -ax : ax;
        if (const auto t = rayPlaneT(ray, c, n)) {
            const Vec3 p = ray.origin + ray.dir * *t;
            if (distance(p, c) <= s.radius) consider(*t, end, n);
        }
    }
    // |w + d t|^2 = r^2 with w, d the parts square to the axis.
    const Vec3 o = ray.origin - s.base;
    const Vec3 w = o - ax * dot(o, ax);
    const Vec3 d = ray.dir - ax * dot(ray.dir, ax);
    const double A = dot(d, d), B = 2 * dot(w, d), C = dot(w, w) - s.radius * s.radius;
    const double disc = B * B - 4 * A * C;
    if (A > 1e-12 && disc >= 0) {
        for (double sign : {-1.0, 1.0}) {
            const double t = (-B + sign * std::sqrt(disc)) / (2 * A);
            if (t < 0) continue;
            const Vec3 p = ray.origin + ray.dir * t;
            const double h = dot(p - s.base, ax);
            if (h < 0 || h > s.height) continue;
            const Vec3 radial = (p - s.base) - ax * h;
            consider(t, 2, normalized(radial));
            break;
        }
    }
    return best;
}

std::optional<Plane> facePlane(const Solid& s, int face) {
    if (s.kind == SolidKind::Cylinder) {
        const Vec3 ax = normalized(s.axis);
        if (face == 0) return Plane::make(0, {}, s.base, -ax, levelX(-ax));
        if (face == 1) return Plane::make(0, {}, s.base + ax * s.height, ax, levelX(ax));
        return std::nullopt;
    }
    if (face < 0 || static_cast<std::size_t>(face) >= s.faces.size()) return std::nullopt;
    const auto& f = s.faces[static_cast<std::size_t>(face)];
    if (f.size() < 3) return std::nullopt;
    Vec3 c;
    for (int i : f) c += s.vertices[static_cast<std::size_t>(i)];
    c = c / static_cast<double>(f.size());
    const Vec3 n = newellNormal(s.vertices, f);
    return Plane::make(0, {}, c, n, levelX(n));
}

std::vector<Vec3> faceOutline(const Solid& s, int face, int segments) {
    std::vector<Vec3> out;
    if (s.kind == SolidKind::Cylinder) {
        if (face != 0 && face != 1) return out;
        const Vec3 ax = normalized(s.axis);
        const Vec3 c = face == 0 ? s.base : s.base + ax * s.height;
        const Vec3 u = anyPerpendicular(ax), v = cross(ax, u);
        for (int i = 0; i < segments; ++i) {
            const double a = 2 * kPi * i / segments;
            out.push_back(c + (u * std::cos(a) + v * std::sin(a)) * s.radius);
        }
        return out;
    }
    if (face < 0 || static_cast<std::size_t>(face) >= s.faces.size()) return out;
    for (int i : s.faces[static_cast<std::size_t>(face)]) out.push_back(s.vertices[static_cast<std::size_t>(i)]);
    return out;
}

std::optional<double> rayPlaneSquare(const Ray3& ray, const Plane& plane, double halfSize) {
    const auto t = plane.intersect(ray);
    if (!t) return std::nullopt;
    const Vec2 p = plane.fromWorld(ray.origin + ray.dir * *t);
    if (std::fabs(p.x) > halfSize || std::fabs(p.y) > halfSize) return std::nullopt;
    return t;
}

std::optional<MeshHit> rayMesh(const Ray3& ray, const KernelMesh& m) {
    std::optional<MeshHit> best;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const Vec3 a = m.positions[m.indices[t]], b = m.positions[m.indices[t + 1]], c = m.positions[m.indices[t + 2]];
        // Moller-Trumbore.
        const Vec3 e1 = b - a, e2 = c - a, p = cross(ray.dir, e2);
        const double det = dot(e1, p);
        if (std::fabs(det) < 1e-12) continue;
        const double inv = 1.0 / det;
        const Vec3 s = ray.origin - a;
        const double u = dot(s, p) * inv;
        if (u < 0 || u > 1) continue;
        const Vec3 q = cross(s, e1);
        const double v = dot(ray.dir, q) * inv;
        if (v < 0 || u + v > 1) continue;
        const double d = dot(e2, q) * inv;
        if (d < 0) continue;
        if (!best || d < best->t) best = MeshHit{d, m.triangleFace.empty() ? -1 : m.triangleFace[t / 3], ray.origin + ray.dir * d};
    }
    return best;
}

std::vector<std::array<Vec3, 3>> meshFaceTriangles(const KernelMesh& m, int face) {
    std::vector<std::array<Vec3, 3>> out;
    for (std::size_t t = 0; t + 2 < m.indices.size() && t / 3 < m.triangleFace.size(); t += 3)
        if (m.triangleFace[t / 3] == face)
            out.push_back({m.positions[m.indices[t]], m.positions[m.indices[t + 1]], m.positions[m.indices[t + 2]]});
    return out;
}

const Solid* findSolid(const std::vector<Solid>& solids, SolidId id) {
    for (const auto& s : solids)
        if (s.id == id) return &s;
    return nullptr;
}

Pick pickAt(const Design& design, const Camera3D& cam, Vec2 screenPx, const PickOptions& opts) {
    const Ray3 ray = pickRay(cam, screenPx);
    // How far the nearest surface is: sketch geometry hidden behind it doesn't count.
    double surfaceT = 1e300;
    if (opts.faces) {
        for (const Solid& s : design.allSolids())
            if (const auto h = raySolid(ray, s)) surfaceT = std::min(surfaceT, h->t);
        if (opts.part && !opts.part->empty())
            if (const auto h = rayMesh(ray, *opts.part)) surfaceT = std::min(surfaceT, h->t);
    }

    // 1. Sketch geometry, on screen.
    if (opts.sketches) {
        double bestPx = opts.sketchTolPx;
        Pick best;
        for (const auto& sk : design.sketches()) {
            if (sk.id == opts.skipSketch) continue;
            const Plane& pl = design.planeOf(sk);
            for (const auto& w : sketchGeometryInWorld(sk, pl, 2.0, true)) {
                for (std::size_t i = 0; i + 1 < w.points.size(); ++i) {
                    const auto a = cam.project(w.points[i]), b = cam.project(w.points[i + 1]);
                    if (cam.perspective && (a.depth <= 0 || b.depth <= 0)) continue;
                    double u = 0;
                    const Vec2 q = closestPointOnSegment(screenPx, a.screen, b.screen, &u);
                    const double d = distance(q, screenPx);
                    const Vec3 at = lerp(w.points[i], w.points[i + 1], u);
                    if (d < bestPx && dot(at - ray.origin, ray.dir) <= surfaceT + 0.5) {
                        bestPx = d;
                        best.kind = Pick::Kind::Sketch;
                        best.sketch = sk.id;
                        best.plane = pl.id;
                        best.point = lerp(w.points[i], w.points[i + 1], u);
                        best.t = dot(best.point - ray.origin, ray.dir);
                    }
                }
            }
        }
        if (best.kind == Pick::Kind::Sketch) return best;
    }

    // 2. Faces: the nearest surface hit; picked only if it is planar.
    if (opts.faces) {
        std::optional<FaceHit> near;
        SolidId nearSolid = 0;
        bool planar = false;
        for (const Solid& s : design.allSolids()) {
            if (const auto h = raySolid(ray, s); h && (!near || h->t < near->t)) {
                near = h;
                nearSolid = s.id;
                planar = s.kind == SolidKind::Polyhedron || h->face != 2;
            }
        }
        // The part: its nearest face, if nearer than any solid.
        if (opts.part && !opts.part->empty())
            if (const auto h = rayMesh(ray, *opts.part); h && (!near || h->t < near->t)) {
                Pick p;
                const auto& faces = opts.part->faces;
                if (h->face < 0 || h->face >= static_cast<int>(faces.size()) || !faces[static_cast<std::size_t>(h->face)].planar)
                    return {};  // a curved face: nothing to sketch on, and it hides what is behind
                p.kind = Pick::Kind::BodyFace;
                p.face = h->face;
                p.tag = faces[static_cast<std::size_t>(h->face)].tag;
                p.point = h->point;
                p.t = h->t;
                return p;
            }
        if (near && planar) {
            Pick p;
            p.kind = Pick::Kind::Face;
            p.solid = nearSolid;
            p.face = near->face;
            p.point = near->point;
            p.t = near->t;
            return p;
        }
        if (near) return {};  // a round side: nothing to pick, and it hides what is behind
    }

    // 3. Plane squares.
    if (opts.planes) {
        const double half = design.planeDisplayHalfSize();
        Pick best;
        for (const auto& pl : design.planes()) {
            if (!pl.isOrigin()) continue;  // other planes belong to their sketches
            if (const auto t = rayPlaneSquare(ray, pl, half); t && (best.kind == Pick::Kind::None || *t < best.t)) {
                best.kind = Pick::Kind::Plane;
                best.plane = pl.id;
                best.t = *t;
                best.point = ray.origin + ray.dir * *t;
            }
        }
        return best;
    }
    return {};
}

}  // namespace pensketch
