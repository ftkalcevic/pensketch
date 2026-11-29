#include "pensketch/edit.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "pensketch/dimension.h"
#include "pensketch/fitting.h"
#include "pensketch/spline.h"

namespace pensketch {

namespace {

Primitive* findIn(std::vector<Primitive>& g, PrimitiveId id) {
    for (auto& p : g)
        if (p.id == id) return &p;
    return nullptr;
}
const Primitive* findIn(const std::vector<Primitive>& g, PrimitiveId id) {
    for (const auto& p : g)
        if (p.id == id) return &p;
    return nullptr;
}

// A new shape for an existing primitive: keeps who it is.
Primitive reshaped(const Primitive& who, Primitive shape) {
    shape.id = who.id;
    shape.source = who.source;
    shape.alsoFrom = who.alsoFrom;
    shape.construction = who.construction;
    return shape;
}

bool usesPoints(ConstraintType t) { return t == ConstraintType::Coincident || t == ConstraintType::Tangent; }

PointRef other(PointRef r) { return r == PointRef::Start ? PointRef::End : PointRef::Start; }

}  // namespace

std::vector<Handle> handlesOf(const Primitive& p) {
    std::vector<Handle> h;
    switch (p.kind) {
        case PrimitiveKind::Line:
            h.push_back({p.id, HandleKind::Start, p.a});
            h.push_back({p.id, HandleKind::End, p.b});
            h.push_back({p.id, HandleKind::Middle, (p.a + p.b) * 0.5});
            break;
        case PrimitiveKind::Arc:
            h.push_back({p.id, HandleKind::Start, p.a});
            h.push_back({p.id, HandleKind::End, p.b});
            h.push_back({p.id, HandleKind::Middle, pointAt(p, 0.5)});
            break;
        case PrimitiveKind::Circle:
            h.push_back({p.id, HandleKind::Centre, p.centre});
            h.push_back({p.id, HandleKind::Rim, p.centre + Vec2{p.radius, 0}});
            break;
        case PrimitiveKind::Spline: {
            const std::size_t n = p.ctrl.size();
            if (!p.closed && n >= 2) {
                h.push_back({p.id, HandleKind::Start, p.a});
                h.push_back({p.id, HandleKind::End, p.b});
            }
            for (std::size_t i = 0; i < n; ++i) {
                if (!p.closed && (i == 0 || i + 1 == n)) continue;  // those are the ends
                h.push_back({p.id, HandleKind::Control, p.ctrl[i], static_cast<int>(i)});
            }
            break;
        }
    }
    return h;
}

std::vector<Handle> visibleHandles(const std::vector<Primitive>& geometry, PrimitiveId selected) {
    std::vector<Handle> out;
    for (const auto& p : geometry) {
        if (p.id == selected) {
            for (const auto& h : handlesOf(p)) out.push_back(h);
        } else if (p.hasEnds()) {
            out.push_back({p.id, HandleKind::Start, p.a});
            out.push_back({p.id, HandleKind::End, p.b});
        }
    }
    return out;
}

std::optional<Handle> hitHandle(const std::vector<Primitive>& geometry, Vec2 p, double radius, PrimitiveId selected) {
    std::optional<Handle> best;
    double bestD = radius;
    for (const auto& h : visibleHandles(geometry, selected)) {
        // At a corner two ends sit on top of each other: the selected piece's wins.
        const double d = distance(p, h.pos) - (h.id == selected ? 1e-6 : 0.0);
        if (d <= bestD) {
            bestD = d;
            best = h;
        }
    }
    return best;
}

std::optional<PrimitiveId> hitPrimitive(const std::vector<Primitive>& geometry, Vec2 p, double radius) {
    std::optional<PrimitiveId> best;
    double bestD = radius;
    for (const auto& g : geometry) {
        const double d = distanceTo(g, p);
        if (d <= bestD) {
            bestD = d;
            best = g.id;
        }
    }
    return best;
}

std::vector<Constraint> shapeConstraints(const std::vector<Constraint>& constraints, PrimitiveId id) {
    std::set<PrimitiveId> shape{id};
    bool grew = true;
    while (grew) {
        grew = false;
        for (const auto& c : constraints) {
            const bool in1 = shape.count(c.p1) != 0, in2 = c.p2 && shape.count(c.p2) != 0;
            if (in1 != in2 && c.p2) {
                shape.insert(in1 ? c.p2 : c.p1);
                grew = true;
            }
        }
    }
    std::vector<Constraint> out;
    for (const auto& c : constraints)
        if (shape.count(c.p1)) out.push_back(c);
    return out;
}

// ---- Dragging ----

// ---- Snapping ----

std::optional<Snap> findSnap(const std::vector<Primitive>& geometry, Vec2 p, double radius,
                             const std::set<PrimitiveId>& exclude) {
    if (!(radius > 0)) return std::nullopt;
    // Key points: ends, centres (arcs and circles), line middles.
    struct Key {
        Vec2 pos;
        SnapKind kind;
        PrimitiveId id;
        PointRef ref;
    };
    std::vector<Key> keys;
    for (const auto& g : geometry) {
        if (exclude.count(g.id)) continue;
        if (g.hasEnds()) {
            keys.push_back({g.a, SnapKind::End, g.id, PointRef::Start});
            keys.push_back({g.b, SnapKind::End, g.id, PointRef::End});
        }
        if (g.isRound()) keys.push_back({g.centre, SnapKind::Centre, g.id, PointRef::Centre});
        if (g.kind == PrimitiveKind::Line) keys.push_back({(g.a + g.b) * 0.5, SnapKind::Midpoint, g.id, PointRef::Centre});
    }
    // 1. A key point. Ends and centres beat middles when about as near.
    std::optional<Snap> best;
    double bestD = radius;
    for (const Key& k : keys) {
        const double d = distance(p, k.pos) + (k.kind == SnapKind::Midpoint ? 0.15 * radius : 0.0);
        if (d <= bestD) {
            bestD = d;
            Snap s;
            s.kind = k.kind;
            s.pos = k.pos;
            s.id = k.id;
            s.ref = k.ref;
            best = s;
        }
    }
    if (best) return best;
    // 2. Lined up with a key point, horizontally and/or vertically.
    Snap a;
    a.kind = SnapKind::Align;
    a.pos = p;
    double dx = radius, dy = radius;
    for (const Key& k : keys) {
        if (k.kind == SnapKind::Midpoint) continue;
        if (std::fabs(p.x - k.pos.x) < dx) {
            dx = std::fabs(p.x - k.pos.x);
            a.pos.x = k.pos.x;
            a.alignX = k.pos;
        }
        if (std::fabs(p.y - k.pos.y) < dy) {
            dy = std::fabs(p.y - k.pos.y);
            a.pos.y = k.pos.y;
            a.alignY = k.pos;
        }
    }
    if (a.alignX || a.alignY) return a;
    // 3. On a line or curve.
    std::optional<Snap> on;
    double onD = radius;
    for (const auto& g : geometry) {
        if (exclude.count(g.id)) continue;
        const auto poly = toPolyline(g, std::max(length(g) / 200.0, 1e-3));
        for (std::size_t i = 0; i + 1 < poly.size(); ++i) {
            const Vec2 c = closestPointOnSegment(p, poly[i], poly[i + 1]);
            const double d = distance(p, c);
            if (d < onD) {
                onD = d;
                Snap s;
                s.kind = SnapKind::OnCurve;
                s.pos = c;
                s.id = g.id;
                on = s;
            }
        }
    }
    return on;
}

DragSession::DragSession(std::vector<Primitive> geometry, const std::vector<Constraint>& constraints, Handle handle,
                         Vec2 grab)
    : g_(std::move(geometry)), shape_(shapeConstraints(constraints, handle.id)), h_(handle),
      offset_(handle.pos - grab), last_(handle.pos) {
    solve_.converged = true;
    // Don't snap to itself, or to the pieces joined to it (they move with it).
    exclude_.insert(handle.id);
    for (const auto& c : constraints)
        if (c.type == ConstraintType::Coincident && c.p2 && c.involves(handle.id))
            exclude_.insert(c.p1 == handle.id ? c.p2 : c.p1);
}

Vec2 DragSession::snapped(Vec2 target) {
    snap_.reset();
    if (!snapOn_ || !(snapRadius_ > 0)) return target;
    const Primitive* d = findIn(g_, h_.id);
    if (!d) return target;
    switch (h_.kind) {
        case HandleKind::Start:
        case HandleKind::End:
        case HandleKind::Centre:
        case HandleKind::Control:
            snap_ = findSnap(g_, target, snapRadius_, exclude_);
            snapRef_ = h_.kind == HandleKind::Start ? PointRef::Start
                       : h_.kind == HandleKind::End ? PointRef::End
                                                    : PointRef::Centre;
            return snap_ ? snap_->pos : target;
        case HandleKind::Middle: {
            if (d->kind != PrimitiveKind::Line) return target;
            // Moving the whole line: whichever end (or its middle) snaps nearest.
            const Vec2 delta = target - (d->a + d->b) * 0.5;
            std::optional<Snap> best;
            double bestD = 1e300;
            Vec2 shift{0, 0};
            const std::pair<PointRef, Vec2> pts[] = {{PointRef::Start, d->a + delta}, {PointRef::End, d->b + delta}};
            for (const auto& [ref, at] : pts) {
                auto s = findSnap(g_, at, snapRadius_, exclude_);
                if (!s) continue;
                const bool point = s->kind != SnapKind::Align && s->kind != SnapKind::OnCurve;
                const double dd = distance(at, s->pos) - (point ? snapRadius_ : 0.0);  // points first
                if (dd < bestD) {
                    bestD = dd;
                    best = s;
                    shift = s->pos - at;
                    snapRef_ = ref;
                }
            }
            snap_ = best;
            return target + shift;
        }
        case HandleKind::Rim:
            return target;
    }
    return target;
}

std::optional<Constraint> DragSession::snapConstraint() const {
    if (!snap_ || snap_->id == 0) return std::nullopt;
    if (snap_->kind != SnapKind::End && snap_->kind != SnapKind::Centre && snap_->kind != SnapKind::Midpoint)
        return std::nullopt;
    if (h_.kind == HandleKind::Control || h_.kind == HandleKind::Rim) return std::nullopt;
    const Primitive* d = nullptr;
    const Primitive* o = nullptr;
    for (const auto& p : g_) {
        if (p.id == h_.id) d = &p;
        if (p.id == snap_->id) o = &p;
    }
    if (!d || !o) return std::nullopt;
    Constraint c;
    c.p1 = h_.id;
    c.r1 = snapRef_;
    c.p2 = snap_->id;
    c.r2 = snap_->ref;
    // A centre on a centre: concentric. Anything else point on point: coincident.
    c.type = (c.r1 == PointRef::Centre && c.r2 == PointRef::Centre && d->isRound() && o->isRound())
                 ? ConstraintType::Concentric
                 : ConstraintType::Coincident;
    if (c.type == ConstraintType::Coincident && c.r1 == PointRef::Centre && d->kind == PrimitiveKind::Line) return std::nullopt;
    return c;
}

void DragSession::moveTo(Vec2 pointer, int maxIterations) {
    const Vec2 raw = pointer + offset_;
    const Vec2 target = snapped(raw);
    if (distance(target, last_) < 1e-9) return;
    moved_ = true;
    apply(target, maxIterations);
    last_ = target;
}

SolveResult DragSession::finish() {
    if (moved_) apply(last_, 60);
    return solve_;
}

void DragSession::apply(Vec2 target, int maxIterations) {
    Primitive* d = findIn(g_, h_.id);
    if (!d) return;
    std::vector<SolvePin> pins;
    auto pin = [&](PointRef r) {
        SolvePin p;
        p.id = d->id;
        p.ref = r;
        p.pos = pointOf(*d, r);
        pins.push_back(p);
    };
    switch (h_.kind) {
        case HandleKind::Start:
        case HandleKind::End: {
            const PointRef r = h_.kind == HandleKind::Start ? PointRef::Start : PointRef::End;
            *d = withEndAt(*d, r, target);
            pin(r);
            break;
        }
        case HandleKind::Middle:
            if (d->kind == PrimitiveKind::Line) {
                const Vec2 delta = target - (d->a + d->b) * 0.5;
                d->a = d->a + delta;
                d->b = d->b + delta;
                pin(PointRef::Start);
                pin(PointRef::End);
            } else if (d->kind == PrimitiveKind::Arc) {
                const Primitive n = Primitive::arcThrough(d->a, target, d->b);
                if (n.kind != PrimitiveKind::Arc) return;  // on the chord: no arc there
                *d = reshaped(*d, n);
                pin(PointRef::Start);
                pin(PointRef::End);
                pin(PointRef::Centre);
            }
            break;
        case HandleKind::Centre:
            d->centre = target;
            pin(PointRef::Centre);
            break;
        case HandleKind::Control: {
            if (d->kind != PrimitiveKind::Spline || h_.index < 0 || static_cast<std::size_t>(h_.index) >= d->ctrl.size())
                return;
            d->ctrl[static_cast<std::size_t>(h_.index)] = target;
            d->syncEnds();
            SolvePin cp;
            cp.id = d->id;
            cp.ctrlIndex = h_.index;
            cp.pos = target;
            pins.push_back(cp);
            break;
        }
        case HandleKind::Rim: {
            d->radius = std::max(0.1, distance(d->centre, target));
            pin(PointRef::Centre);
            SolvePin r;
            r.id = d->id;
            r.isRadius = true;
            r.radius = d->radius;
            pins.push_back(r);
            break;
        }
    }
    h_.pos = target;
    if (shape_.empty()) {
        solve_ = SolveResult{};
        solve_.converged = true;
        return;
    }
    SolveOptions o;
    o.maxIterations = maxIterations;
    o.pins = pins;
    solve_ = solveConstraints(g_, shape_, o);
}

// ---- One-shot edits ----

bool removePrimitive(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints, PrimitiveId id) {
    const auto it = std::find_if(geometry.begin(), geometry.end(), [&](const Primitive& p) { return p.id == id; });
    if (it == geometry.end()) return false;
    geometry.erase(it);
    constraints.erase(std::remove_if(constraints.begin(), constraints.end(),
                                     [&](const Constraint& c) { return c.involves(id); }),
                      constraints.end());
    return true;
}

namespace {

struct MergePlan {
    PrimitiveId other = 0;
    PointRef jointThis = PointRef::End, jointOther = PointRef::Start;
};

std::optional<MergePlan> planMerge(const std::vector<Primitive>& g, const std::vector<Constraint>& cons,
                                   PrimitiveId id) {
    const Primitive* p = findIn(g, id);
    if (!p || !p->hasEnds()) return std::nullopt;
    for (const auto& c : cons) {
        if (c.type != ConstraintType::Coincident || !c.involves(id) || !c.p2 || c.p1 == c.p2) continue;
        const bool first = c.p1 == id;
        const PrimitiveId oid = first ? c.p2 : c.p1;
        const PointRef rt = first ? c.r1 : c.r2, ro = first ? c.r2 : c.r1;
        if (rt == PointRef::Centre || ro == PointRef::Centre) continue;
        const Primitive* o = findIn(g, oid);
        if (!o || o->kind != p->kind || !o->hasEnds()) continue;
        // Only two pieces may meet there: merging would cut a third one loose.
        int atJoint = 0;
        for (const auto& k : cons) {
            if (k.type != ConstraintType::Coincident) continue;
            if ((k.p1 == id && k.r1 == rt) || (k.p2 == id && k.r2 == rt) || (k.p1 == oid && k.r1 == ro) ||
                (k.p2 == oid && k.r2 == ro))
                ++atJoint;
        }
        if (atJoint > 1) continue;
        const Vec2 joint = pointOf(*p, rt), farP = pointOf(*p, other(rt)), farO = pointOf(*o, other(ro));
        // It must carry straight on through the joint (not turn or fold back).
        const Vec2 outP = rt == PointRef::End ? tangentAt(*p, PointRef::End) : tangentAt(*p, PointRef::Start) * -1.0;
        const Vec2 inO = ro == PointRef::Start ? tangentAt(*o, PointRef::Start) : tangentAt(*o, PointRef::End) * -1.0;
        const double turnLimit = p->kind == PrimitiveKind::Spline ? 30.0 : 3.0;  // splines refit: a soft kink is fine
        if (dot(outP, inO) < std::cos(turnLimit * kPi / 180.0)) continue;
        (void)farP;
        if (p->kind == PrimitiveKind::Spline) {
            // Two splines that carry on into each other: refit as one.
        } else if (p->kind == PrimitiveKind::Line) {
            const Vec2 u = normalized(p->b - p->a);
            const double len = length(*p) + length(*o);
            const double off = std::fabs(cross(u, farO - joint));
            if (off > std::max(0.05, 0.005 * len)) continue;
        } else {
            const double r = std::max(p->radius, o->radius);
            if (distance(p->centre, o->centre) > 0.02 * r + 0.05) continue;
            if (std::fabs(p->radius - o->radius) > 0.02 * r + 0.05) continue;
            if (std::fabs(sweep(*p)) + std::fabs(sweep(*o)) > 2.0 * kPi - 1e-3) continue;  // would close a circle
        }
        return MergePlan{oid, rt, ro};
    }
    return std::nullopt;
}

}  // namespace

std::optional<PrimitiveId> mergeCandidate(const std::vector<Primitive>& geometry,
                                          const std::vector<Constraint>& constraints, PrimitiveId id) {
    const auto plan = planMerge(geometry, constraints, id);
    if (!plan) return std::nullopt;
    return plan->other;
}

std::optional<PrimitiveId> mergeWithNeighbour(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints,
                                              PrimitiveId id) {
    const auto plan = planMerge(geometry, constraints, id);
    if (!plan) return std::nullopt;
    if (findIn(geometry, id)->kind == PrimitiveKind::Spline)
        return chainToSpline(geometry, constraints, {id, plan->other}, {});
    Primitive* p = findIn(geometry, id);
    const Primitive o = *findIn(geometry, plan->other);
    const PointRef farRefP = other(plan->jointThis), farRefO = other(plan->jointOther);
    const Vec2 joint = pointOf(*p, plan->jointThis), farP = pointOf(*p, farRefP), farO = pointOf(o, farRefO);

    Primitive n = p->kind == PrimitiveKind::Line ? Primitive::line(farP, farO) : Primitive::arcThrough(farP, joint, farO);
    n = reshaped(*p, n);
    for (StrokeId s : std::vector<StrokeId>{o.source})
        if (s && s != n.source && std::find(n.alsoFrom.begin(), n.alsoFrom.end(), s) == n.alsoFrom.end())
            n.alsoFrom.push_back(s);
    for (StrokeId s : o.alsoFrom)
        if (s && s != n.source && std::find(n.alsoFrom.begin(), n.alsoFrom.end(), s) == n.alsoFrom.end())
            n.alsoFrom.push_back(s);

    // Constraints: the far end of this piece is the new start, the far end of
    // the other is the new end; the joint is gone.
    std::vector<Constraint> out;
    for (Constraint c : constraints) {
        const bool onP = c.involves(id), onO = c.involves(o.id);
        if (onP && onO) continue;  // between the two: the join itself, parallel, ...
        if ((onP || onO) && isDimension(c.type)) continue;  // the merged piece's size is new
        if (!onP && !onO) {
            out.push_back(c);
            continue;
        }
        bool drop = false;
        auto remap = [&](PrimitiveId& pid, PointRef& ref) {
            if (pid != id && pid != o.id) return;
            const bool fromO = pid == o.id;
            pid = id;
            if (!usesPoints(c.type) || ref == PointRef::Centre) return;
            const PointRef far = fromO ? farRefO : farRefP;
            if (ref == far) ref = fromO ? PointRef::End : PointRef::Start;
            else drop = true;  // it was on the joint, which is no longer an end
        };
        remap(c.p1, c.r1);
        if (c.p2) remap(c.p2, c.r2);
        if (drop || (c.p2 && c.p1 == c.p2)) continue;
        bool dup = false;
        for (const auto& k : out) dup = dup || sameConstraint(k, c);
        if (!dup) out.push_back(c);
    }
    *p = n;
    geometry.erase(std::find_if(geometry.begin(), geometry.end(), [&](const Primitive& q) { return q.id == o.id; }));
    constraints = std::move(out);
    return id;
}

bool toggleLineArc(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints, PrimitiveId id,
                   const std::vector<Vec2>& ink) {
    Primitive* p = findIn(geometry, id);
    if (!p || p->kind == PrimitiveKind::Circle) return false;
    Primitive n;
    if (p->kind == PrimitiveKind::Arc) {
        n = Primitive::line(p->a, p->b);
    } else {
        const Vec2 a = p->a, b = p->b, m = (a + b) * 0.5;
        const double len = distance(a, b);
        if (len < 1e-9) return false;
        const Vec2 nrm = perp(normalized(b - a));
        // The ink beside this line (not near its ends).
        std::vector<Vec2> pts;
        double side = 0;
        for (Vec2 q : ink) {
            double t = 0;
            closestPointOnSegment(q, a, b, &t);
            if (t < 0.1 || t > 0.9) continue;
            if (distancePointSegment(q, a, b) > std::max(2.0, 0.25 * len)) continue;
            pts.push_back(q);
            side += dot(q - m, nrm);
        }
        Vec2 mid;
        const double meanOff = pts.empty() ? 0.0 : side / static_cast<double>(pts.size());
        bool fitted = false;
        if (pts.size() >= 4 && std::fabs(meanOff) > 0.02 * len) {
            // Circle through a and b with its centre on the bisector, least squares.
            double num = 0, den = 0;
            for (Vec2 q : pts) {
                const double w = 2.0 * dot(a - q, nrm);
                const double rhs = dot(a, a) - dot(q, q) - 2.0 * dot(a - q, m);
                num += w * rhs;
                den += w * w;
            }
            if (den > 1e-12 && std::fabs(num / den) < 50.0 * len) {
                const Vec2 c = m + nrm * (num / den);
                const double r = distance(a, c);
                const Vec2 toMid = distance(m, c) > 1e-9 ? normalized(m - c) : nrm;
                mid = c + toMid * r;
                if ((dot(mid - m, nrm) > 0) != (meanOff > 0)) mid = c - toMid * r;
                fitted = true;
            }
        }
        if (!fitted) mid = m + nrm * (0.15 * len * (meanOff < 0 ? -1.0 : 1.0));
        n = Primitive::arcThrough(a, mid, b);
        if (n.kind != PrimitiveKind::Arc) return false;
    }
    *p = reshaped(*p, n);
    constraints.erase(std::remove_if(constraints.begin(), constraints.end(),
                                     [&](const Constraint& c) {
                                         return c.involves(id) && c.type != ConstraintType::Coincident;
                                     }),
                      constraints.end());
    return true;
}

bool canRemoveControlPoint(const Primitive& p, int index) {
    if (p.kind != PrimitiveKind::Spline || p.ctrl.size() <= 4 || index < 0) return false;
    const std::size_t i = static_cast<std::size_t>(index);
    if (i >= p.ctrl.size()) return false;
    return p.closed || (i != 0 && i + 1 != p.ctrl.size());
}

namespace {
// Re-fits a spline to its own shape with n control points, ends and end directions kept.
bool refitSpline(Primitive& p, std::size_t n) {
    std::vector<Vec2> pts;
    const int samples = 240;
    for (int i = 0; i <= samples; ++i) {
        if (p.closed && i == samples) break;
        pts.push_back(pointAt(p, static_cast<double>(i) / samples));
    }
    SplineFitOptions o;
    // Its own parameters to start from: uniform knots map t to about the same place.
    for (int i = 0; i < static_cast<int>(pts.size()); ++i) o.params.push_back(static_cast<double>(i) / samples);
    o.closed = p.closed;
    o.minCtrl = o.maxCtrl = static_cast<int>(n);
    o.tolMm = 0;
    o.smooth = 1e-6;
    o.passes = 12;
    if (!p.closed) {
        o.start = p.ctrl.front();
        o.end = p.ctrl.back();
        o.startDir = tangentAt(p, PointRef::Start);
        o.endDir = tangentAt(p, PointRef::End);
    }
    const SplineFit f = fitSpline(pts, o);
    if (f.ctrl.size() != n) return false;
    p.ctrl = f.ctrl;
    p.syncEnds();
    return true;
}
}  // namespace

bool removeControlPoint(std::vector<Primitive>& geometry, PrimitiveId id, int index) {
    Primitive* p = findIn(geometry, id);
    if (!p || !canRemoveControlPoint(*p, index)) return false;
    // Take the point away, then smooth the result with one fewer point: the
    // curve relaxes where the point was pulling it.
    Primitive q = *p;
    q.ctrl.erase(q.ctrl.begin() + index);
    q.syncEnds();
    if (!refitSpline(q, q.ctrl.size())) return false;
    *p = q;
    return true;
}

bool addControlPoint(std::vector<Primitive>& geometry, PrimitiveId id) {
    Primitive* p = findIn(geometry, id);
    if (!p || p->kind != PrimitiveKind::Spline || p->ctrl.size() >= 40) return false;
    Primitive q = *p;
    if (!refitSpline(q, q.ctrl.size() + 1)) return false;
    *p = q;
    return true;
}

int removeConstraintsOn(std::vector<Constraint>& constraints, PrimitiveId id) {
    const std::size_t before = constraints.size();
    constraints.erase(std::remove_if(constraints.begin(), constraints.end(),
                                     [&](const Constraint& c) {
                                         return c.involves(id) && c.type != ConstraintType::Coincident;
                                     }),
                      constraints.end());
    return static_cast<int>(before - constraints.size());
}

bool removeConstraint(std::vector<Constraint>& constraints, ConstraintId id) {
    const auto it = std::find_if(constraints.begin(), constraints.end(), [&](const Constraint& c) { return c.id == id; });
    if (it == constraints.end()) return false;
    constraints.erase(it);
    return true;
}

Vec2 constraintLabelPos(const std::vector<Primitive>& geometry, const Constraint& c, double offsetMm) {
    return constraintAnchor(geometry, c) + Vec2{offsetMm, offsetMm};
}

std::optional<ConstraintId> hitConstraintLabel(const std::vector<Primitive>& geometry,
                                               const std::vector<Constraint>& constraints, Vec2 p,
                                               double offsetMm, double radiusMm) {
    std::optional<ConstraintId> best;
    double bestD = radiusMm;
    for (const auto& c : constraints) {
        if (c.type == ConstraintType::Coincident || isDimension(c.type)) continue;  // dimensions have their own
        const double d = distance(p, constraintLabelPos(geometry, c, offsetMm));
        if (d <= bestD) {
            bestD = d;
            best = c.id;
        }
    }
    return best;
}

}  // namespace pensketch
