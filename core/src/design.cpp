#include "pensketch/design.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace pensketch {

Design::Design() : planes_(originPlanes()) {}

const Plane* Design::findPlane(PlaneId id) const {
    for (const auto& p : planes_)
        if (p.id == id) return &p;
    return nullptr;
}

PlaneId Design::addPlane(Plane p) {
    if (p.id == 0 || findPlane(p.id)) p.id = nextPlaneId_;
    nextPlaneId_ = std::max(nextPlaneId_, p.id + 1);
    if (p.name.empty()) p.name = "Plane " + std::to_string(p.id - kFirstUserPlane + 1);
    planes_.push_back(p);
    ++revision_;
    return p.id;
}

Sketch* Design::findSketch(SketchId id) {
    for (auto& s : sketches_)
        if (s.id == id) return &s;
    return nullptr;
}

const Sketch* Design::findSketch(SketchId id) const {
    for (const auto& s : sketches_)
        if (s.id == id) return &s;
    return nullptr;
}

Sketch& Design::addSketch(PlaneId plane, std::string name, bool freeInk) {
    Sketch s;
    s.plane = plane;
    s.freeInk = freeInk;
    if (name.empty()) {
        int n = 1;
        for (const auto& o : sketches_) n += o.freeInk == freeInk ? 1 : 0;
        name = (freeInk ? "Free ink " : "Sketch ") + std::to_string(n);
    }
    s.name = std::move(name);
    return addSketch(std::move(s));
}

Sketch& Design::addSketch(Sketch s) {
    if (s.id == 0 || findSketch(s.id)) s.id = nextSketchId_;
    nextSketchId_ = std::max(nextSketchId_, s.id + 1);
    sketches_.push_back(std::move(s));
    ++revision_;
    return sketches_.back();
}

bool Design::removeSketch(SketchId id) {
    for (auto it = sketches_.begin(); it != sketches_.end(); ++it)
        if (it->id == id) {
            sketches_.erase(it);
            if (activeSketch == id) activeSketch = 0;
            ++revision_;
            return true;
        }
    return false;
}

const Plane& Design::planeOf(const Sketch& s) const {
    if (const Plane* p = findPlane(s.plane)) return *p;
    return planes_.front();
}

std::vector<Solid> Design::allSolids() const {
    std::vector<Solid> out = root_.solids();
    for (const auto& s : sketches_) out.insert(out.end(), s.content.solids().begin(), s.content.solids().end());
    return out;
}

void Design::setFeatures(std::vector<Feature> f) {
    features_ = std::move(f);
    ++revision_;
}

const Feature* Design::findFeature(FeatureId id) const {
    for (const auto& f : features_)
        if (f.id == id) return &f;
    return nullptr;
}

FeatureId Design::newFeatureId() const {
    FeatureId m = 0;
    for (const auto& f : features_) m = std::max(m, f.id);
    return m + 1;
}

std::vector<FeatureId> Design::featuresUsing(SketchId sketch) const {
    std::vector<FeatureId> out;
    for (const auto& f : features_)
        if (f.sketch == sketch) out.push_back(f.id);
    return out;
}

bool Design::updatePlane(const Plane& p) {
    for (auto& q : planes_)
        if (q.id == p.id) {
            if (q == p) return false;
            q = p;
            ++revision_;
            return true;
        }
    return false;
}

Box3 Design::bounds() const {
    Box3 b;
    for (const Solid& s : allSolids()) {
        const Box3 sb = s.bounds();
        if (!sb.empty()) {
            b.add(sb.min);
            b.add(sb.max);
        }
    }
    for (const auto& s : sketches_) {
        const Plane& pl = planeOf(s);
        Rect r = s.content.bounds();
        for (const auto& g : s.content.geometry()) r.addRect(pensketch::bounds(g));
        if (r.empty()) continue;
        for (Vec2 c : {Vec2{r.minX, r.minY}, Vec2{r.maxX, r.minY}, Vec2{r.maxX, r.maxY}, Vec2{r.minX, r.maxY}})
            b.add(pl.sketchToWorld(c));
    }
    return b;
}

double Design::planeDisplayHalfSize() const {
    // Big enough to frame what there is, in round numbers, at least 50 mm.
    const Box3 b = bounds();
    double reach = 0;
    if (!b.empty())
        for (double v : {b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z}) reach = std::max(reach, std::fabs(v));
    // The next of 50, 100, 200, 500, 1000, 2000, ... past 1.1 x the reach.
    double h = 50;
    for (double base = 100; h < reach * 1.1; base *= 10)
        for (double m : {1.0, 2.0, 5.0})
            if (h < reach * 1.1) h = base * m;
    return h;
}

std::uint64_t Design::contentRevision() const {
    std::uint64_t r = revision_ * 1000003ull + root_.revision();
    for (const auto& s : sketches_) r = r * 31ull + s.content.revision() + s.id;
    return r;
}

std::vector<WorldPolyline> sketchGeometryInWorld(const Sketch& sketch, const Plane& plane, double maxSegmentMm,
                                                 bool withInk) {
    std::vector<WorldPolyline> out;
    const Document& d = sketch.content;
    for (const auto& g : d.geometry()) {
        WorldPolyline w;
        w.construction = g.construction;
        w.primitive = g.id;
        for (Vec2 p : toPolyline(g, maxSegmentMm)) w.points.push_back(plane.sketchToWorld(p));  // circles come closed
        out.push_back(std::move(w));
    }
    if (withInk) {
        for (const auto& s : d.strokes()) {
            if (d.isConverted(s.id) || s.points.empty()) continue;
            WorldPolyline w;
            w.ink = true;
            w.construction = s.construction;
            for (const auto& p : s.points) w.points.push_back(plane.sketchToWorld(p.pos));
            out.push_back(std::move(w));
        }
    }
    return out;
}

}  // namespace pensketch
