// InkController: constraints applied on purpose (Constrain: pick two pieces or
// points, choose what holds between them), and symmetry about a line.
#include <algorithm>
#include <cmath>
#include <set>

#include "pensketch/edit.h"
#include "pensketch/geometry.h"
#include "pensketch/ink_controller.h"
#include "pensketch/undo.h"

namespace pensketch {

namespace {

bool isLine(const Primitive& p) { return p.kind == PrimitiveKind::Line; }

// A point picked on a piece, or the piece itself (an arc or circle picked
// whole counts as itself for tangency and equality, and as its centre for
// points).
bool isPoint(const Primitive&, PointRef r) { return r != PointRef::Whole; }

Vec2 mirrorPoint(Vec2 p, const Primitive& axis) {
    const Vec2 u = normalized(axis.b - axis.a);
    const Vec2 f = axis.a + u * dot(p - axis.a, u);
    return f * 2.0 - p;
}

}  // namespace

std::vector<InkController::ConstrainChoice> InkController::constrainChoices(PrimitiveId a, PointRef ra, PrimitiveId b,
                                                                            PointRef rb) const {
    std::vector<ConstrainChoice> out;
    const Primitive* pa = doc_.findPrimitive(a);
    const Primitive* pb = doc_.findPrimitive(b);
    if (!pa || !pb) return out;
    auto add = [&](const char* label, ConstraintType t, int variant = 0) { out.push_back({label, t, variant}); };
    const bool wa = !isPoint(*pa, ra), wb = !isPoint(*pb, rb);
    if (a == b && wa && wb) {
        // The same piece twice: what holds for it alone.
        if (isLine(*pa)) {
            add("Horizontal", ConstraintType::Horizontal);
            add("Vertical", ConstraintType::Vertical);
        }
        return out;
    }
    if (wa && wb) {
        if (isLine(*pa) && isLine(*pb)) {
            add("Parallel", ConstraintType::Parallel);
            add("Perpendicular", ConstraintType::Perpendicular);
            add("Equal length", ConstraintType::EqualLength);
            add("Symmetric about a line", ConstraintType::Symmetric);
        } else if (isLine(*pa) != isLine(*pb) && (pa->isRound() || pb->isRound()) &&
                   (isLine(*pa) || isLine(*pb))) {
            add("Tangent", ConstraintType::Tangent);
        } else if (pa->isRound() && pb->isRound()) {
            add("Tangent (outside)", ConstraintType::Tangent, 0);
            add("Tangent (inside)", ConstraintType::Tangent, 1);
            add("Concentric", ConstraintType::Concentric);
            add("Equal radius", ConstraintType::EqualRadius);
            add("Symmetric about a line", ConstraintType::Symmetric);
        }
        return out;
    }
    if (!wa && !wb) {
        // Two points (ends, middles, centres).
        if (!(a == b && ra == rb)) {
            if (ra == PointRef::Centre && rb == PointRef::Centre && pa->isRound() && pb->isRound())
                add("Concentric", ConstraintType::Concentric);
            else
                add("Coincident", ConstraintType::Coincident);
            add("Symmetric about a line", ConstraintType::Symmetric);
        }
        return out;
    }
    return out;  // a point and a piece: nothing yet
}

bool InkController::canStartConstrain() const { return canStartPairDimension(); }

void InkController::startConstrain() {
    if (!canStartConstrain()) return;
    startPairDimension();
    pickFor_ = PickFor::Constrain;
}

void InkController::pickConstrainSecond(PrimitiveId firstId, PointRef firstRef, PrimitiveId id, PointRef ref) {
    ConstrainRequest r;
    r.a = firstId;
    r.ra = firstRef;
    r.b = id;
    r.rb = ref;
    // A round piece picked by its centre handle is the piece for tangency
    // and the like, unless the other pick is a point.
    const Primitive* pa = doc_.findPrimitive(firstId);
    const Primitive* pb = doc_.findPrimitive(id);
    if (!pa || !pb) return;
    const bool pointA = r.ra != PointRef::Whole && !(pa->isRound() && r.ra == PointRef::Centre);
    const bool pointB = r.rb != PointRef::Whole && !(pb->isRound() && r.rb == PointRef::Centre);
    if (!pointA && !pointB) {
        if (pa->isRound()) r.ra = PointRef::Whole;
        if (pb->isRound()) r.rb = PointRef::Whole;
    } else {
        if (pa->isRound() && r.ra == PointRef::Whole) r.ra = PointRef::Centre;
        if (pb->isRound() && r.rb == PointRef::Whole) r.rb = PointRef::Centre;
    }
    r.choices = constrainChoices(r.a, r.ra, r.b, r.rb);
    selectedPrimitive_ = 0;
    constrainRequest_ = r;  // empty choices: the app says nothing fits
}

std::optional<InkController::ConstrainRequest> InkController::takeConstrainRequest() {
    auto r = constrainRequest_;
    constrainRequest_.reset();
    return r;
}

InkController::DimensionResult InkController::applyConstraints(std::vector<Constraint> add, const char* name) {
    cancel();
    if (add.empty()) return DimensionResult::Invalid;
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    std::vector<ConstraintId> ids;
    for (auto& k : add) {
        bool dup = false;
        for (const auto& e : c) dup = dup || sameConstraint(e, k);
        if (dup) continue;
        k.id = doc_.newConstraintId();
        ids.push_back(k.id);
        c.push_back(k);
    }
    if (ids.empty()) return DimensionResult::Ok;  // already there
    // Everything the new constraints touch, solved together.
    std::vector<Constraint> shape;
    std::set<ConstraintId> seen;
    for (const auto& k : add)
        for (const auto& s : shapeConstraints(c, k.p1))
            if (seen.insert(s.id).second) shape.push_back(s);
    SolveOptions so;
    so.maxIterations = 150;
    auto worst = [&](const std::vector<Primitive>& gg) {
        double e = 0;
        for (const auto& k : c)
            if (std::find(ids.begin(), ids.end(), k.id) != ids.end()) e = std::max(e, constraintError(gg, k));
        return e;
    };
    // First with the arcs' and circles' sizes held, so a circle made tangent
    // moves to touch rather than swelling; if that can't work, sizes may change.
    SolveResult r;
    double err = 0;
    {
        std::vector<Primitive> held = g;
        SolveOptions sp = so;
        for (const auto& k : add)
            for (PrimitiveId id : {k.p1, k.p2})
                if (const Primitive* p = doc_.findPrimitive(id); p && p->isRound()) {
                    SolvePin pin;
                    pin.id = id;
                    pin.isRadius = true;
                    pin.radius = p->radius;
                    sp.pins.push_back(pin);
                }
        r = solveConstraints(held, shape, sp);
        err = worst(held);
        if (!sp.pins.empty() && r.converged && err <= 1e-3) {
            g = std::move(held);
        } else {
            r = solveConstraints(g, shape, so);
            err = worst(g);
        }
    }
    lastSolve_ = r;
    if (!r.converged || err > 1e-3) return DimensionResult::Conflict;
    // Met only by shrinking a line or circle to nothing (level and upright at
    // once, say): that's a conflict too.
    for (const auto& p : g)
        if (const Primitive* q = doc_.findPrimitive(p.id)) {
            const double before = q->isRound() ? q->radius : length(*q);
            const double after = p.isRound() ? p.radius : length(p);
            if (before > 1e-6 && after < 0.05 * before) return DimensionResult::Conflict;
        }
    commitGeometry(name, std::move(g), std::move(c));
    return DimensionResult::Ok;
}

InkController::DimensionResult InkController::applyConstrain(const ConstrainRequest& r, std::size_t choice) {
    if (choice >= r.choices.size()) return DimensionResult::Invalid;
    const ConstrainChoice& ch = r.choices[choice];
    if (ch.type == ConstraintType::Symmetric) {
        // Needs the line to mirror about: the next tap picks it.
        symA_ = r.a;
        symRa_ = r.ra;
        symB_ = r.b;
        symRb_ = r.rb;
        pairFirstId_ = r.a;
        pickFor_ = PickFor::Axis;
        changes_ |= kChangeSelection;
        return DimensionResult::Ok;
    }
    Constraint k;
    k.type = ch.type;
    k.p1 = r.a;
    if (ch.type != ConstraintType::Horizontal && ch.type != ConstraintType::Vertical) k.p2 = r.b;
    switch (ch.type) {
        case ConstraintType::Coincident:
            k.r1 = r.ra;
            k.r2 = r.rb;
            break;
        case ConstraintType::Tangent: {
            const Primitive* pa = doc_.findPrimitive(r.a);
            const Primitive* pb = doc_.findPrimitive(r.b);
            if (!pa || !pb) return DimensionResult::Invalid;
            // Touching: a line by itself, an arc or circle by its centre.
            k.r1 = pa->isRound() ? PointRef::Centre : PointRef::Whole;
            k.r2 = pb->isRound() ? PointRef::Centre : PointRef::Whole;
            k.axis = static_cast<std::uint8_t>(ch.variant);
            break;
        }
        default: break;
    }
    return applyConstraints({k}, constraintName(ch.type));
}

std::vector<Constraint> InkController::symmetricConstraints(PrimitiveId a, PointRef ra, PrimitiveId b, PointRef rb,
                                                            PrimitiveId axis) const {
    std::vector<Constraint> out;
    const Primitive* pa = doc_.findPrimitive(a);
    const Primitive* pb = doc_.findPrimitive(b);
    const Primitive* ax = doc_.findPrimitive(axis);
    if (!pa || !pb || !ax || !isLine(*ax) || axis == a || axis == b) return out;
    auto sym = [&](PointRef r1, PointRef r2) {
        Constraint k;
        k.type = ConstraintType::Symmetric;
        k.p1 = a;
        k.r1 = r1;
        k.p2 = b;
        k.r2 = r2;
        k.p3 = axis;
        out.push_back(k);
    };
    if (ra != PointRef::Whole || rb != PointRef::Whole) {
        sym(ra == PointRef::Whole ? PointRef::Centre : ra, rb == PointRef::Whole ? PointRef::Centre : rb);
        return out;
    }
    if (isLine(*pa) && isLine(*pb)) {
        // End to end, whichever way round the mirror image lies nearer.
        const Vec2 ma = mirrorPoint(pa->a, *ax);
        if (distance(ma, pb->a) <= distance(ma, pb->b)) {
            sym(PointRef::Start, PointRef::Start);
            sym(PointRef::End, PointRef::End);
        } else {
            sym(PointRef::Start, PointRef::End);
            sym(PointRef::End, PointRef::Start);
        }
    } else if (pa->isRound() && pb->isRound()) {
        sym(PointRef::Centre, PointRef::Centre);
        Constraint e;
        e.type = ConstraintType::EqualRadius;
        e.p1 = a;
        e.p2 = b;
        out.push_back(e);
    }
    return out;
}

void InkController::pickAxis(PrimitiveId id) {
    pairFirstId_ = 0;
    pickFor_ = PickFor::Dimension;
    changes_ |= kChangeSelection;
    const auto add = symmetricConstraints(symA_, symRa_, symB_, symRb_, id);
    symmetricResult_ = add.empty() ? DimensionResult::Invalid : applyConstraints(add, "Symmetric");
}

bool InkController::canStartMirror() const {
    if (tool_ != Tool::Select) return false;
    if (selectedPrimitive_ && doc_.findPrimitive(selectedPrimitive_)) return true;
    return !selectedPieces_.empty();
}

void InkController::startMirror() {
    if (!canStartMirror()) return;
    mirrorIds_ = selectedPieces_;
    if (selectedPrimitive_ &&
        std::find(mirrorIds_.begin(), mirrorIds_.end(), selectedPrimitive_) == mirrorIds_.end())
        mirrorIds_.push_back(selectedPrimitive_);
    pairFirstId_ = mirrorIds_.front();
    pickFor_ = PickFor::Mirror;
    changes_ |= kChangeSelection;
}

std::optional<int> InkController::takeMirrorResult() {
    auto r = mirrorResult_;
    mirrorResult_.reset();
    return r;
}

int InkController::mirrorSelectedAcross(PrimitiveId axisId) {
    cancel();
    std::vector<PrimitiveId> ids = mirrorIds_;
    if (ids.empty()) {
        ids = selectedPieces_;
        if (selectedPrimitive_) ids.push_back(selectedPrimitive_);
    }
    mirrorIds_.clear();
    const Primitive* axis = doc_.findPrimitive(axisId);
    if (!axis) return 0;
    auto res = mirrorPieces(doc_.geometry(), doc_.constraints(), ids, axisId, [this] { return doc_.newPrimitiveId(); });
    if (!res) return 0;
    // Each copy gets the mirror image of its ink (the part of the stroke it
    // was fitted from), so it can be erased and shows like the rest.
    std::vector<std::unique_ptr<Command>> parts;
    for (auto& q : res->geometry) {
        const auto orig = std::find_if(res->copies.begin(), res->copies.end(),
                                       [&](const auto& kv) { return kv.second == q.id; });
        if (orig == res->copies.end()) continue;
        const Primitive* p = doc_.findPrimitive(orig->first);
        if (!p) continue;
        Stroke s;
        const auto poly = toPolyline(*p, 0.5);
        auto near = [&](Vec2 v) {
            for (std::size_t i = 0; i + 1 < poly.size(); ++i)
                if (distance(v, closestPointOnSegment(v, poly[i], poly[i + 1])) < 1.5) return true;
            return false;
        };
        for (const auto& st : doc_.strokes()) {
            if (!p->from(st.id)) continue;
            s.style = st.style;
            s.construction = st.construction;
            for (const auto& pt : st.points)
                if (near(pt.pos)) {
                    StrokePoint m = pt;
                    m.pos = mirrorAcross(pt.pos, *axis);
                    s.points.push_back(m);
                }
        }
        if (s.points.size() < 2) {
            // No ink to go by: the piece itself.
            s.points.clear();
            s.style = style;
            s.construction = q.construction;
            double t = 0;
            for (Vec2 v : toPolyline(q, 1.0)) {
                StrokePoint m;
                m.pos = v;
                m.timeMs = (t += 8);
                s.points.push_back(m);
            }
        }
        auto add = std::make_unique<AddStrokeCommand>(std::move(s));
        add->apply(doc_);
        q.source = add->strokeId();
        parts.push_back(std::move(add));
    }
    for (auto& c : res->constraints)
        if (c.id == 0) c.id = doc_.newConstraintId();
    // Tidy once: the copies sit exactly mirrored already, so little moves.
    std::vector<Constraint> shape;
    std::set<ConstraintId> seen;
    for (const auto& [o, q] : res->copies)
        for (const auto& k : shapeConstraints(res->constraints, q))
            if (seen.insert(k.id).second) shape.push_back(k);
    lastSolve_ = solveConstraints(res->geometry, shape);
    auto g = std::make_unique<GeometryCommand>("Mirror", doc_.geometry(), doc_.constraints(), res->geometry,
                                               res->constraints);
    g->apply(doc_);
    parts.push_back(std::move(g));
    undo_.pushApplied(std::make_unique<CompositeCommand>("Mirror", std::move(parts)));
    changes_ |= kChangeDocument | kChangeSelection;
    // The copies are what's selected now.
    selectedPrimitive_ = 0;
    selectedPieces_.clear();
    for (const auto& [o, q] : res->copies) selectedPieces_.push_back(q);
    if (selectedPieces_.size() == 1) {
        selectedPrimitive_ = selectedPieces_.front();
        selectedPieces_.clear();
    }
    dropStaleState();
    return static_cast<int>(res->copies.size());
}

std::optional<InkController::DimensionResult> InkController::takeSymmetricResult() {
    auto r = symmetricResult_;
    symmetricResult_.reset();
    return r;
}

}  // namespace pensketch
