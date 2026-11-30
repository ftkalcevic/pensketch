// The OpenCASCADE geometry kernel. Platform-free: OCCT headers stay in this
// file, behind core/include/pensketch/kernel.h.
//
// Each feature's regions become planar faces (wires of lines, arcs, circles
// and B-splines), swept into prisms (BRepPrimAPI_MakePrism), then fused into
// or cut from the part (BRepAlgoAPI_Fuse / Cut). Every face carries a tag:
// the prism's first and last shapes are the start and end caps, the faces it
// generates from each profile edge are that sketch piece's sides; booleans'
// Modified / IsDeleted history carries the tags on to the result.
#include "pensketch/kernel.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <NCollection_Array1.hxx>
#include <NCollection_IndexedMap.hxx>
#include <Poly_Triangulation.hxx>
#include <ShapeFix_Face.hxx>
#include <Standard_Failure.hxx>
#include <Standard_Version.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <cmath>

#include "pensketch/spline.h"

namespace pensketch {

namespace {

using ShapeMap = NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher>;

gp_Pnt P(Vec3 v) { return gp_Pnt(v.x, v.y, v.z); }
Vec3 V(const gp_Pnt& p) { return {p.X(), p.Y(), p.Z()}; }
Vec3 V(const gp_Vec& p) { return {p.X(), p.Y(), p.Z()}; }

struct Tagged {
    TopoDS_Shape face;
    FaceTag tag;
};

class Fail : public std::exception {
public:
    explicit Fail(const char* m) : msg_(m) {}
    const char* what() const noexcept override { return msg_; }

private:
    const char* msg_;
};

// One sketch piece as an edge, in world mm (moved by `offset`).
TopoDS_Edge makeEdge(const Primitive& p, const Plane& pl, Vec3 offset) {
    auto w = [&](Vec2 q) { return P(pl.sketchToWorld(q) + offset); };
    switch (p.kind) {
        case PrimitiveKind::Line: {
            BRepBuilderAPI_MakeEdge me(w(p.a), w(p.b));
            if (!me.IsDone()) throw Fail("a line could not be made");
            return me.Edge();
        }
        case PrimitiveKind::Arc: {
            GC_MakeArcOfCircle arc(w(p.a), w(pointAt(p, 0.5)), w(p.b));
            if (!arc.IsDone()) throw Fail("an arc could not be made");
            BRepBuilderAPI_MakeEdge me(arc.Value());
            if (!me.IsDone()) throw Fail("an arc could not be made");
            return me.Edge();
        }
        case PrimitiveKind::Circle: {
            const Vec3 c = pl.sketchToWorld(p.centre) + offset;
            gp_Ax2 ax(P(c), gp_Dir(pl.normal.x, pl.normal.y, pl.normal.z));
            BRepBuilderAPI_MakeEdge me(gp_Circ(ax, p.radius));
            if (!me.IsDone()) throw Fail("a circle could not be made");
            return me.Edge();
        }
        case PrimitiveKind::Spline: {
            const int n = static_cast<int>(p.ctrl.size());
            if (n < 4) throw Fail("a spline has too few control points");
            NCollection_Array1<gp_Pnt> poles(1, n);
            for (int i = 0; i < n; ++i) poles.SetValue(i + 1, w(p.ctrl[static_cast<std::size_t>(i)]));
            occ::handle<Geom_BSplineCurve> curve;
            if (!p.closed) {
                // Clamped uniform: n - 2 distinct knots, the ends repeated 4 times.
                const int nk = n - 2;
                NCollection_Array1<double> knots(1, nk);
                NCollection_Array1<int> mults(1, nk);
                for (int i = 0; i < nk; ++i) {
                    knots.SetValue(i + 1, static_cast<double>(i) / (nk - 1));
                    mults.SetValue(i + 1, i == 0 || i == nk - 1 ? 4 : 1);
                }
                curve = new Geom_BSplineCurve(poles, knots, mults, 3, false);
            } else {
                // Periodic uniform: n + 1 knots, each once.
                NCollection_Array1<double> knots(1, n + 1);
                NCollection_Array1<int> mults(1, n + 1);
                for (int i = 0; i <= n; ++i) {
                    knots.SetValue(i + 1, static_cast<double>(i) / n);
                    mults.SetValue(i + 1, 1);
                }
                curve = new Geom_BSplineCurve(poles, knots, mults, 3, true);
            }
            BRepBuilderAPI_MakeEdge me(curve);
            if (!me.IsDone()) throw Fail("a spline could not be made");
            return me.Edge();
        }
    }
    throw Fail("unknown sketch piece");
}

TopoDS_Wire makeWire(const KernelLoop& loop, const Plane& pl, Vec3 offset) {
    BRepBuilderAPI_MakeWire mw;
    for (const auto& k : loop.pieces) mw.Add(makeEdge(k.prim, pl, offset));
    if (!mw.IsDone()) throw Fail("the profile isn't one closed loop");
    return mw.Wire();
}

// The sketch piece an edge of a profile face came from (by where its middle lies).
const KernelPiece* sourceOf(const TopoDS_Edge& e, const FeatureInput& f, const KernelRegion& r, Vec3 offset) {
    BRepAdaptor_Curve c(e);
    const gp_Pnt mid = c.Value(0.5 * (c.FirstParameter() + c.LastParameter()));
    const Vec2 q = f.plane.worldToSketch(V(mid) - offset);
    const KernelPiece* best = nullptr;
    double bestD = 1e300;
    auto look = [&](const KernelLoop& l) {
        for (const auto& k : l.pieces) {
            const double d = distanceTo(k.prim, q);
            if (d < bestD) {
                bestD = d;
                best = &k;
            }
        }
    };
    look(r.outer);
    for (const auto& h : r.holes) look(h);
    return best;
}

double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return props.Mass();
}

class OcctKernel final : public GeometryKernel {
public:
    std::string name() const override { return std::string("OpenCASCADE ") + OCC_VERSION_COMPLETE; }
    bool booleans() const override { return true; }
    void reset() override {
        part_ = TopoDS_Shape();
        tags_.clear();
    }

    FeatureResult apply(const FeatureInput& f) override {
        FeatureResult r;
        r.id = f.id;
        const TopoDS_Shape savedPart = part_;
        const std::vector<Tagged> savedTags = tags_;
        try {
            if (f.kind == FeatureKind::Cut && part_.IsNull()) throw Fail("there is nothing to cut yet");
            double start = f.start, end = f.end;
            if (f.throughAll && !part_.IsNull()) {
                Bnd_Box box;
                BRepBndLib::Add(part_, box);
                const double diag = std::sqrt(box.SquareExtent());
                double x0, y0, z0, x1, y1, z1;
                box.Get(x0, y0, z0, x1, y1, z1);
                const Vec3 centre{0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1)};
                end = start + 2 * (diag + distance(centre, f.plane.origin)) + 10;
            }
            for (std::size_t ri = 0; ri < f.regions.size(); ++ri) applyRegion(f, f.regions[ri], static_cast<int>(ri), start, end);
        } catch (const Standard_Failure& e) {
            r.ok = false;
            r.message = std::string("OpenCASCADE: ") + (e.what());
        } catch (const std::exception& e) {
            r.ok = false;
            r.message = e.what();
        }
        if (!r.ok) {
            part_ = savedPart;
            tags_ = savedTags;
        }
        return r;
    }

    std::vector<KernelFace> faces() const override {
        std::vector<KernelFace> out;
        if (part_.IsNull()) return out;
        ShapeMap map;
        TopExp::MapShapes(part_, TopAbs_FACE, map);
        for (int i = 1; i <= map.Extent(); ++i) out.push_back(faceInfo(TopoDS::Face(map(i))));
        return out;
    }

    KernelMesh mesh(double deflection) const override {
        KernelMesh m;
        if (part_.IsNull()) return m;
        BRepMesh_IncrementalMesh mesher(part_, deflection, false, 0.35, true);
        ShapeMap faces;
        TopExp::MapShapes(part_, TopAbs_FACE, faces);
        for (int fi = 1; fi <= faces.Extent(); ++fi) {
            const TopoDS_Face face = TopoDS::Face(faces(fi));
            const int faceIndex = static_cast<int>(m.faces.size());
            m.faces.push_back(faceInfo(face));
            TopLoc_Location loc;
            const occ::handle<Poly_Triangulation>& tri = BRep_Tool::Triangulation(face, loc);
            if (tri.IsNull()) continue;
            const gp_Trsf trsf = loc.Transformation();
            const bool reversed = face.Orientation() == TopAbs_REVERSED;
            BRepAdaptor_Surface surf(face);
            const auto base = static_cast<std::uint32_t>(m.positions.size());
            for (int i = 1; i <= tri->NbNodes(); ++i) {
                m.positions.push_back(V(tri->Node(i).Transformed(trsf)));
                Vec3 n{0, 0, 0};
                if (tri->HasUVNodes()) {
                    const gp_Pnt2d uv = tri->UVNode(i);
                    gp_Pnt p;
                    gp_Vec du, dv;
                    surf.D1(uv.X(), uv.Y(), p, du, dv);
                    n = normalized(V(du.Crossed(dv).Transformed(trsf)));
                    if (reversed) n = -n;
                }
                m.normals.push_back(n);
            }
            for (int t = 1; t <= tri->NbTriangles(); ++t) {
                int a, b, c;
                tri->Triangle(t).Get(a, b, c);
                if (reversed) std::swap(b, c);
                const std::uint32_t ia = base + static_cast<std::uint32_t>(a - 1), ib = base + static_cast<std::uint32_t>(b - 1),
                                    ic = base + static_cast<std::uint32_t>(c - 1);
                m.indices.insert(m.indices.end(), {ia, ib, ic});
                m.triangleFace.push_back(faceIndex);
                // Faces without UV nodes: flat normals.
                const Vec3 fn = normalized(cross(m.positions[ib] - m.positions[ia], m.positions[ic] - m.positions[ia]));
                for (std::uint32_t k : {ia, ib, ic})
                    if (length(m.normals[k]) < 0.5) m.normals[k] = fn;
            }
        }
        ShapeMap edges;
        TopExp::MapShapes(part_, TopAbs_EDGE, edges);
        for (int ei = 1; ei <= edges.Extent(); ++ei) {
            const TopoDS_Edge e = TopoDS::Edge(edges(ei));
            if (BRep_Tool::Degenerated(e)) continue;
            BRepAdaptor_Curve c(e);
            GCPnts_TangentialDeflection pts(c, 0.15, deflection);
            std::vector<Vec3> line;
            for (int i = 1; i <= pts.NbPoints(); ++i) line.push_back(V(pts.Value(i)));
            if (line.size() >= 2) m.edges.push_back(std::move(line));
        }
        m.volume = volumeOf(part_);
        return m;
    }

private:
    TopoDS_Shape part_;
    std::vector<Tagged> tags_;

    FaceTag tagOf(const TopoDS_Shape& face) const {
        for (const auto& t : tags_)
            if (t.face.IsSame(face)) return t.tag;
        return {};
    }

    KernelFace faceInfo(const TopoDS_Face& face) const {
        KernelFace kf;
        kf.tag = tagOf(face);
        BRepAdaptor_Surface surf(face);
        kf.planar = surf.GetType() == GeomAbs_Plane;
        if (kf.planar) {
            double u0, u1, v0, v1;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            gp_Pnt p;
            gp_Vec du, dv;
            surf.D1(0.5 * (u0 + u1), 0.5 * (v0 + v1), p, du, dv);
            Vec3 n = normalized(V(du.Crossed(dv)));
            if (face.Orientation() == TopAbs_REVERSED) n = -n;
            kf.plane = Plane::make(0, {}, V(p), n, levelXAxis(n));
        }
        return kf;
    }

    void applyRegion(const FeatureInput& f, const KernelRegion& reg, int regionIndex, double start, double end) {
        const Vec3 offset = f.direction * start;
        BRepBuilderAPI_MakeFace mf(makeWire(reg.outer, f.plane, offset), true);
        if (!mf.IsDone()) throw Fail("the profile isn't flat and closed");
        for (const auto& h : reg.holes) {
            TopoDS_Wire w = makeWire(h, f.plane, offset);
            w.Reverse();
            mf.Add(w);
        }
        ShapeFix_Face fix(mf.Face());
        fix.FixOrientation();
        fix.Perform();
        const TopoDS_Face profile = fix.Face();

        const Vec3 sweep = f.direction * (end - start);
        BRepPrimAPI_MakePrism prism(profile, gp_Vec(sweep.x, sweep.y, sweep.z));
        prism.Build();
        if (!prism.IsDone()) throw Fail("the extrusion could not be made");
        TopoDS_Shape tool = prism.Shape();

        // Tag the prism's faces.
        std::vector<Tagged> toolTags;
        toolTags.push_back({prism.FirstShape(), {f.id, FaceRole::StartCap, 0, regionIndex}});
        toolTags.push_back({prism.LastShape(), {f.id, FaceRole::EndCap, 0, regionIndex}});
        std::vector<std::pair<PrimitiveId, int>> seen;
        for (TopExp_Explorer ex(profile, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(ex.Current());
            const KernelPiece* src = sourceOf(e, f, reg, offset);
            const PrimitiveId id = src ? src->source : 0;
            int n = 0;
            bool found = false;
            for (auto& s : seen)
                if (s.first == id) {
                    n = ++s.second;
                    found = true;
                }
            if (!found) seen.push_back({id, 0});
            for (const TopoDS_Shape& g : prism.Generated(e))
                if (g.ShapeType() == TopAbs_FACE) toolTags.push_back({g, {f.id, FaceRole::Side, id, n}});
        }

        if (part_.IsNull()) {
            part_ = tool;
            tags_ = toolTags;
            return;
        }
        // Join or cut, carrying the tags through the history.
        std::unique_ptr<BRepAlgoAPI_BooleanOperation> op;
        if (f.kind == FeatureKind::Cut) op = std::make_unique<BRepAlgoAPI_Cut>(part_, tool);
        else op = std::make_unique<BRepAlgoAPI_Fuse>(part_, tool);
        if (!op->IsDone() || op->HasErrors()) throw Fail(f.kind == FeatureKind::Cut ? "the cut failed" : "the join failed");
        const TopoDS_Shape result = op->Shape();
        ShapeMap resultFaces;
        TopExp::MapShapes(result, TopAbs_FACE, resultFaces);
        std::vector<Tagged> next;
        auto carry = [&](const std::vector<Tagged>& from) {
            for (const auto& t : from) {
                if (op->IsDeleted(t.face)) continue;
                const auto& mods = op->Modified(t.face);
                if (!mods.IsEmpty()) {
                    for (const TopoDS_Shape& m : mods) next.push_back({m, t.tag});
                } else if (resultFaces.Contains(t.face)) {
                    next.push_back(t);
                }
            }
        };
        carry(tags_);
        carry(toolTags);
        part_ = result;
        tags_ = std::move(next);
    }
};

}  // namespace

std::unique_ptr<GeometryKernel> makeGeometryKernel() { return std::make_unique<OcctKernel>(); }

}  // namespace pensketch
