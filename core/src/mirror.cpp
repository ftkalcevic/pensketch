// Mirroring pieces across a line: copies tied to the originals by symmetric
// constraints (as Alibre's sketch mirror does), so the two sides stay
// mirror images through the solver.
#include <cmath>
#include <functional>
#include <map>
#include <set>

#include "pensketch/edit.h"

namespace pensketch {

namespace {

const Primitive* findIn(const std::vector<Primitive>& g, PrimitiveId id) {
    for (const auto& p : g)
        if (p.id == id) return &p;
    return nullptr;
}

}  // namespace

Vec2 mirrorAcross(Vec2 p, const Primitive& axis) {
    const Vec2 d = axis.b - axis.a;
    const double l = length(d);
    if (l < 1e-12) return p;
    const Vec2 u = d / l;
    const Vec2 f = axis.a + u * dot(p - axis.a, u);
    return f * 2.0 - p;
}

std::optional<MirrorResult> mirrorPieces(const std::vector<Primitive>& geometry,
                                         const std::vector<Constraint>& constraints,
                                         const std::vector<PrimitiveId>& ids, PrimitiveId axisId,
                                         const std::function<PrimitiveId()>& newId, double onAxisMm) {
    const Primitive* axis = findIn(geometry, axisId);
    if (!axis || axis->kind != PrimitiveKind::Line || length(*axis) < 1e-9) return std::nullopt;
    const Vec2 u = normalized(axis->b - axis->a);
    auto onAxis = [&](Vec2 p) { return std::fabs(cross(u, p - axis->a)) <= onAxisMm; };

    MirrorResult out;
    out.geometry = geometry;
    out.constraints = constraints;
    std::set<PrimitiveId> wanted(ids.begin(), ids.end());
    wanted.erase(axisId);

    // 1. The copies. A line lying along the mirror line, and a circle centred
    // on it, are their own mirror images: not copied.
    for (const auto& p : geometry) {
        if (!wanted.count(p.id)) continue;
        if (p.kind == PrimitiveKind::Line && onAxis(p.a) && onAxis(p.b)) continue;
        if (p.kind == PrimitiveKind::Circle && onAxis(p.centre)) continue;
        Primitive q = p;
        q.id = newId();
        q.source = 0;
        q.alsoFrom.clear();
        q.a = mirrorAcross(p.a, *axis);
        q.b = mirrorAcross(p.b, *axis);
        q.centre = mirrorAcross(p.centre, *axis);
        q.ccw = !p.ccw;  // a mirror image runs the other way round
        for (auto& c : q.ctrl) c = mirrorAcross(c, *axis);
        if (q.kind == PrimitiveKind::Spline) q.syncEnds();
        out.copies[p.id] = q.id;
        out.geometry.push_back(q);
    }
    if (out.copies.empty()) return std::nullopt;

    // 2. Constraints among the copied pieces carry over (a mirror keeps
    // joins, tangency, equal sizes, parallel and square). Level and upright
    // stay so only when the mirror line is itself level or upright.
    const bool axisLevelOrUpright = std::fabs(u.x) < 1e-9 || std::fabs(u.y) < 1e-9;
    auto mapped = [&](PrimitiveId id) -> PrimitiveId {
        const auto it = out.copies.find(id);
        return it == out.copies.end() ? 0 : it->second;
    };
    for (const auto& c : constraints) {
        const PrimitiveId m1 = mapped(c.p1);
        const PrimitiveId m2 = c.p2 ? mapped(c.p2) : 0;
        if (!m1 || (c.p2 && !m2) || c.p3) continue;
        switch (c.type) {
            case ConstraintType::Horizontal:
            case ConstraintType::Vertical:
                if (!axisLevelOrUpright) continue;
                break;
            case ConstraintType::Coincident:
            case ConstraintType::Parallel:
            case ConstraintType::Perpendicular:
            case ConstraintType::Tangent:
            case ConstraintType::Concentric:
            case ConstraintType::EqualLength:
            case ConstraintType::EqualRadius: break;
            default: continue;  // dimensions and symmetry: not copied (yet)
        }
        Constraint k = c;
        k.id = 0;
        k.p1 = m1;
        k.p2 = m2;
        out.constraints.push_back(k);
    }

    // 3. Tie each copy to its original. Points already joined count once
    // (a chain's corners), so the solver isn't asked the same thing twice.
    std::map<std::pair<PrimitiveId, int>, std::pair<PrimitiveId, int>> parent;
    std::function<std::pair<PrimitiveId, int>(std::pair<PrimitiveId, int>)> root = [&](std::pair<PrimitiveId, int> k) {
        auto it = parent.find(k);
        if (it == parent.end() || it->second == k) return k;
        return it->second = root(it->second);
    };
    for (const auto& c : constraints)
        if (c.type == ConstraintType::Coincident && wanted.count(c.p1) && c.p2 && wanted.count(c.p2)) {
            const auto a = root({c.p1, static_cast<int>(c.r1)}), b = root({c.p2, static_cast<int>(c.r2)});
            if (a != b) parent[a] = b;
        }
    std::set<std::pair<PrimitiveId, int>> tied;
    auto tie = [&](const Primitive& p, PointRef r) {
        const PrimitiveId q = mapped(p.id);
        if (!q) return;
        const auto key = root({p.id, static_cast<int>(r)});
        if (!tied.insert(key).second) return;  // that corner is tied already
        Constraint k;
        k.p1 = p.id;
        k.r1 = r;
        k.p2 = q;
        k.r2 = r;
        if (onAxis(pointOf(p, r))) {
            // On the mirror line: the copy meets the original there, and the
            // point stays on the line.
            k.type = ConstraintType::Coincident;
            out.constraints.push_back(k);
            Constraint on;
            on.type = ConstraintType::Symmetric;  // a point mirrored onto itself: on the line
            on.p1 = p.id;
            on.r1 = r;
            on.p2 = p.id;
            on.r2 = r;
            on.p3 = axisId;
            out.constraints.push_back(on);
            return;
        }
        k.type = ConstraintType::Symmetric;
        k.p3 = axisId;
        out.constraints.push_back(k);
    };
    for (const auto& p : geometry) {
        if (!mapped(p.id)) continue;
        if (p.hasEnds()) {
            tie(p, PointRef::Start);
            tie(p, PointRef::End);
        }
        if (p.isRound()) {
            if (p.kind == PrimitiveKind::Circle) tie(p, PointRef::Centre);
            Constraint e;  // the same size (with the ends, that fixes an arc)
            e.type = ConstraintType::EqualRadius;
            e.p1 = p.id;
            e.p2 = mapped(p.id);
            out.constraints.push_back(e);
        }
    }
    return out;
}

}  // namespace pensketch
