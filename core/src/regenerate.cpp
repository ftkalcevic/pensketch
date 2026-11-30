#include "pensketch/regenerate.h"
#include "pensketch/sketch3d.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

const char* featureKindName(FeatureKind k) { return k == FeatureKind::Cut ? "cut" : "extrude"; }

const char* depthTypeName(DepthType d) {
    switch (d) {
        case DepthType::Blind: return "blind";
        case DepthType::Symmetric: return "symmetric";
        case DepthType::ThroughAll: return "throughAll";
    }
    return "blind";
}

const char* faceRoleName(FaceRole r) {
    switch (r) {
        case FaceRole::StartCap: return "startCap";
        case FaceRole::EndCap: return "endCap";
        case FaceRole::Side: return "side";
    }
    return "side";
}

Vec3 levelXAxis(Vec3 n) {
    if (std::hypot(n.x, n.y) > 1e-6) return normalized(Vec3{-n.y, n.x, 0});
    return {1, 0, 0};
}

Box3 KernelMesh::bounds() const {
    Box3 b;
    for (const Vec3& p : positions) b.add(p);
    return b;
}

const FeatureResult* Regeneration::resultFor(FeatureId id) const {
    for (const auto& r : results)
        if (r.id == id) return &r;
    return nullptr;
}

Vec3 featureDirection(const Feature& f, const Plane& plane) {
    const bool along = (f.kind == FeatureKind::Extrude) != f.flipped;
    return along ? plane.normal : -plane.normal;
}

std::vector<int> chosenRegions(const std::vector<Region>& regions, const std::vector<Vec2>& points) {
    std::vector<int> out;
    if (points.empty()) {
        // Every region not inside another (an outline with its holes).
        for (std::size_t i = 0; i < regions.size(); ++i) {
            bool inner = false;
            for (std::size_t j = 0; j < regions.size() && !inner; ++j)
                inner = j != i && regions[j].area > regions[i].area &&
                        insidePolygon(regions[j].outer.polygon, regions[i].inside);
            if (!inner) out.push_back(static_cast<int>(i));
        }
        return out;
    }
    for (Vec2 p : points) {
        const int r = regionAt(regions, p);
        if (r >= 0 && std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
    }
    return out;
}

std::vector<Vec2> explicitRegions(const std::vector<Region>& regions, const std::vector<Vec2>& points) {
    if (!points.empty()) return points;
    std::vector<Vec2> out;
    for (int ri : chosenRegions(regions, {})) out.push_back(regions[static_cast<std::size_t>(ri)].inside);
    return out;
}

bool featureReady(const Feature& f, const std::vector<Region>& regions, std::string* why) {
    auto no = [&](const char* m) {
        if (why) *why = m;
        return false;
    };
    if (regions.empty()) return no("the sketch has no closed shapes");
    if (chosenRegions(regions, f.regions).empty()) return no("no shape is chosen: tap one to use it");
    if (f.depthType != DepthType::ThroughAll && !(f.depth > 0)) return no("the depth must be more than 0");
    return true;
}

int repairFeatureSketches(Design& d) {
    int changed = 0;
    for (Sketch& s : d.sketches()) {
        bool used = false;
        for (const Feature& f : d.features()) used = used || f.sketch == s.id;
        if (!used) continue;
        Document& doc = s.content;
        std::vector<Primitive> g = doc.geometry();
        if (g.empty()) continue;
        const bool bare = doc.strokes().empty() && doc.constraints().empty();
        std::vector<Constraint> add = outlineConstraints(g, bare, 1e-3, 1, doc.constraints());
        if (!bare)
            add.erase(std::remove_if(add.begin(), add.end(),
                                     [](const Constraint& c) { return c.type != ConstraintType::Coincident; }),
                      add.end());
        if (add.empty()) continue;
        std::vector<Constraint> all = doc.constraints();
        all.insert(all.end(), add.begin(), add.end());
        doc.setGeometry(std::move(g), std::move(all));
        ++changed;
    }
    return changed;
}

namespace {

KernelLoop kernelLoop(const ProfileLoop& l) {
    KernelLoop k;
    for (std::size_t i = 0; i < l.pieces.size(); ++i) k.pieces.push_back({l.pieces[i], l.sources[i]});
    return k;
}

}  // namespace

std::optional<FeatureInput> featureInput(const Design& d, const Feature& f, const Plane& plane, std::string* error) {
    auto fail = [&](const char* why) -> std::optional<FeatureInput> {
        if (error) *error = why;
        return std::nullopt;
    };
    const Sketch* sk = d.findSketch(f.sketch);
    if (!sk) return fail("its sketch is gone");
    if (!(f.depth > 0) && f.depthType != DepthType::ThroughAll) return fail("its depth is zero");
    const std::vector<Region> regions = findRegions(sk->content);
    const std::vector<int> chosen = chosenRegions(regions, f.regions);
    if (chosen.empty()) return fail("the sketch has no closed region there");
    FeatureInput in;
    in.id = f.id;
    in.kind = f.kind;
    in.plane = plane;
    in.direction = featureDirection(f, plane);
    for (int ri : chosen) {
        const Region& r = regions[static_cast<std::size_t>(ri)];
        KernelRegion kr;
        kr.outer = kernelLoop(r.outer);
        for (const auto& h : r.holes) kr.holes.push_back(kernelLoop(h));
        kr.area = r.area;
        in.regions.push_back(std::move(kr));
    }
    switch (f.depthType) {
        case DepthType::Blind:
            in.start = 0;
            in.end = f.depth;
            break;
        case DepthType::Symmetric:
            in.start = -0.5 * f.depth;
            in.end = 0.5 * f.depth;
            break;
        case DepthType::ThroughAll:
            in.start = 0;
            in.end = std::max(f.depth, 1.0);
            in.throughAll = f.kind == FeatureKind::Cut;
            break;
    }
    return in;
}

namespace {

// A plane following its face: same id, name and attachment; on the face's
// plane now, its origin and X carried over as nearly as they go.
Plane followFace(const Plane& old, const Plane& face) {
    Plane p = Plane::make(old.id, old.name, face.origin, face.normal, old.xAxis);
    if (dot(p.xAxis, old.xAxis) < 0.999) p.xAxis = Plane::make(0, {}, face.origin, face.normal, face.xAxis).xAxis;
    p.origin = old.origin - p.normal * dot(old.origin - face.origin, p.normal);
    p.attached = true;
    p.face = old.face;
    return p;
}

const KernelFace* faceWithTag(const std::vector<KernelFace>& faces, const FaceTag& t) {
    for (const auto& f : faces)
        if (f.tag == t) return &f;
    return nullptr;
}

}  // namespace

Regeneration regenerate(const Design& d, GeometryKernel& kernel, const Feature* preview) {
    Regeneration out;
    kernel.reset();
    std::vector<Feature> list = d.features();
    if (preview) {
        auto it = std::find_if(list.begin(), list.end(), [&](const Feature& f) { return f.id == preview->id; });
        if (it != list.end()) *it = *preview;
        else list.push_back(*preview);
    }
    // Planes as they will be (those on faces move as the part is built).
    std::vector<Plane> planes = d.planes();
    auto planeFor = [&](PlaneId id) -> Plane& {
        for (auto& p : planes)
            if (p.id == id) return p;
        return planes.front();
    };
    auto refreshAttached = [&]() {
        const auto faces = kernel.faces();
        for (auto& p : planes) {
            if (!p.attached) continue;
            if (const KernelFace* kf = faceWithTag(faces, p.face); kf && kf->planar) p = followFace(p, kf->plane);
        }
    };
    for (const Feature& f : list) {
        FeatureResult r;
        r.id = f.id;
        const Sketch* sk = d.findSketch(f.sketch);
        if (sk) {
            Plane& pl = planeFor(sk->plane);
            if (pl.attached) refreshAttached();
            std::string why;
            if (auto in = featureInput(d, f, pl, &why)) {
                r = kernel.apply(*in);
                r.id = f.id;
            } else {
                r.ok = false;
                r.message = why;
            }
        } else {
            r.ok = false;
            r.message = "its sketch is gone";
        }
        out.results.push_back(r);
    }
    refreshAttached();
    for (const auto& p : planes)
        if (p.attached)
            if (const Plane* old = d.findPlane(p.id); old && !(*old == p)) out.movedPlanes.push_back(p);
    out.mesh = kernel.mesh();
    return out;
}

}  // namespace pensketch
