// The simple geometry kernel: plain extrusions, each a piece of its own, with
// no booleans (cuts fail). For builds without OpenCASCADE, and for tests.
#include <algorithm>
#include <cmath>

#include "pensketch/kernel.h"
#include "pensketch/profile.h"

namespace pensketch {

namespace {

struct Piece {
    FeatureId id;
    std::vector<Vec3> pos, nrm;
    std::vector<std::uint32_t> idx;
    std::vector<int> triFace;
    std::vector<KernelFace> faces;
    std::vector<std::vector<Vec3>> edges;
    double volume = 0;
};

class SimpleKernel final : public GeometryKernel {
public:
    std::string name() const override { return "simple (extrudes only)"; }
    bool booleans() const override { return false; }
    void reset() override { pieces_.clear(); }

    FeatureResult apply(const FeatureInput& f) override {
        FeatureResult r;
        r.id = f.id;
        if (f.kind == FeatureKind::Cut) {
            r.ok = false;
            r.message = "cuts need OpenCASCADE (this build has the simple kernel)";
            return r;
        }
        Piece p;
        p.id = f.id;
        for (std::size_t ri = 0; ri < f.regions.size(); ++ri) addRegion(p, f, f.regions[ri], static_cast<int>(ri));
        if (p.idx.empty()) {
            r.ok = false;
            r.message = "nothing to extrude";
            return r;
        }
        pieces_.push_back(std::move(p));
        return r;
    }

    std::vector<KernelFace> faces() const override {
        std::vector<KernelFace> out;
        for (const auto& p : pieces_) out.insert(out.end(), p.faces.begin(), p.faces.end());
        return out;
    }

    KernelMesh mesh(double) const override {
        KernelMesh m;
        for (const auto& p : pieces_) {
            const auto base = static_cast<std::uint32_t>(m.positions.size());
            const int faceBase = static_cast<int>(m.faces.size());
            m.positions.insert(m.positions.end(), p.pos.begin(), p.pos.end());
            m.normals.insert(m.normals.end(), p.nrm.begin(), p.nrm.end());
            for (auto i : p.idx) m.indices.push_back(base + i);
            for (int fi : p.triFace) m.triangleFace.push_back(faceBase + fi);
            m.faces.insert(m.faces.end(), p.faces.begin(), p.faces.end());
            m.edges.insert(m.edges.end(), p.edges.begin(), p.edges.end());
            m.volume += p.volume;
        }
        return m;
    }

private:
    std::vector<Piece> pieces_;

    static std::vector<Vec2> ringOf(const KernelLoop& l) {
        std::vector<Vec2> out;
        for (const auto& k : l.pieces) {
            auto pts = toPolyline(k.prim, 1.0);
            if (pts.size() > 1) pts.pop_back();
            out.insert(out.end(), pts.begin(), pts.end());
        }
        return out;
    }

    static void triangle(Piece& p, Vec3 a, Vec3 b, Vec3 c, Vec3 outward, int face) {
        Vec3 n = cross(b - a, c - a);
        if (length(n) < 1e-12) return;
        if (dot(n, outward) < 0) std::swap(b, c);
        const auto base = static_cast<std::uint32_t>(p.pos.size());
        for (Vec3 v : {a, b, c}) {
            p.pos.push_back(v);
            p.nrm.push_back(outward);
        }
        p.idx.insert(p.idx.end(), {base, base + 1, base + 2});
        p.triFace.push_back(face);
    }

    void addRegion(Piece& p, const FeatureInput& f, const KernelRegion& reg, int regionIndex) {
        const Plane& pl = f.plane;
        const Vec3 d = f.direction;
        std::vector<std::vector<Vec2>> rings{ringOf(reg.outer)};
        for (const auto& h : reg.holes) rings.push_back(ringOf(h));
        if (rings[0].size() < 3) return;
        std::vector<Vec2> flat;
        for (const auto& r : rings) flat.insert(flat.end(), r.begin(), r.end());
        auto at = [&](Vec2 q, double s) { return pl.sketchToWorld(q) + d * s; };
        auto inMaterial = [&](Vec2 q) {
            if (!insidePolygon(rings[0], q)) return false;
            for (std::size_t i = 1; i < rings.size(); ++i)
                if (insidePolygon(rings[i], q)) return false;
            return true;
        };

        // Caps.
        const auto tris = triangulate(rings);
        for (int cap = 0; cap < 2; ++cap) {
            KernelFace kf;
            kf.tag = {f.id, cap == 0 ? FaceRole::StartCap : FaceRole::EndCap, 0, regionIndex};
            kf.planar = true;
            const double s = cap == 0 ? f.start : f.end;
            const Vec3 out = cap == 0 ? -d : d;
            kf.plane = Plane::make(0, {}, pl.sketchToWorld(rings[0].front()) + d * s, out, levelXAxis(out));
            const int fi = static_cast<int>(p.faces.size());
            p.faces.push_back(kf);
            for (std::size_t t = 0; t + 2 < tris.size(); t += 3)
                triangle(p, at(flat[tris[t]], s), at(flat[tris[t + 1]], s), at(flat[tris[t + 2]], s), out, fi);
            for (const auto& r : rings) {
                std::vector<Vec3> e;
                for (Vec2 q : r) e.push_back(at(q, s));
                e.push_back(e.front());
                p.edges.push_back(std::move(e));
            }
        }

        // Sides: one face per sketch piece.
        std::vector<const KernelLoop*> loops{&reg.outer};
        for (const auto& h : reg.holes) loops.push_back(&h);
        std::vector<std::pair<PrimitiveId, int>> seen;
        for (const KernelLoop* l : loops)
            for (const auto& k : l->pieces) {
                int n = 0;
                for (auto& s : seen)
                    if (s.first == k.source) n = ++s.second;
                if (n == 0) seen.push_back({k.source, 0});
                KernelFace kf;
                kf.tag = {f.id, FaceRole::Side, k.source, n};
                kf.planar = k.prim.kind == PrimitiveKind::Line;
                const int fi = static_cast<int>(p.faces.size());
                const auto pts = toPolyline(k.prim, 1.0);
                for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                    const Vec2 a = pts[i], b = pts[i + 1];
                    const Vec3 a0 = at(a, f.start), b0 = at(b, f.start), a1 = at(a, f.end), b1 = at(b, f.end);
                    Vec3 out = normalized(cross(b0 - a0, d));
                    // Outward: away from the material.
                    const Vec2 mid = (a + b) * 0.5;
                    const Vec2 edge = b - a;
                    const Vec2 sideA{-edge.y, edge.x};
                    const Vec2 probe = mid + normalized(sideA) * 1e-3;
                    const Vec3 towardProbe = pl.sketchToWorld(probe) - pl.sketchToWorld(mid);
                    if ((dot(out, towardProbe) > 0) == inMaterial(probe)) out = -out;
                    triangle(p, a0, b0, b1, out, fi);
                    triangle(p, a0, b1, a1, out, fi);
                    if (i == 0 && kf.planar) kf.plane = Plane::make(0, {}, (a0 + b1) * 0.5, out, levelXAxis(out));
                }
                p.faces.push_back(kf);
                if (k.prim.hasEnds()) p.edges.push_back({at(k.prim.a, f.start), at(k.prim.a, f.end)});
            }
        p.volume += reg.area * (f.end - f.start);
    }
};

}  // namespace

std::unique_ptr<GeometryKernel> makeSimpleKernel() { return std::make_unique<SimpleKernel>(); }

}  // namespace pensketch
