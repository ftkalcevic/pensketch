// InkController: dimensions (a line's length, an arc's or circle's radius).
#include <algorithm>
#include <cmath>
#include <memory>

#include "pensketch/dimension.h"
#include "pensketch/edit.h"
#include "pensketch/ink_controller.h"

namespace pensketch {

bool InkController::renderedDimensionsAt(Vec2 p) const {
    return hitDimension(doc_.constraints(), doc_.geometry(), p, dimensionTextMm, handleRadiusMm * 0.3).has_value();
}

bool InkController::canDimensionSelected() const {
    if (selectedDimension_) return true;
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    return p && dimensionKindFor(*p).has_value();
}

void InkController::requestDimension() {
    DimensionRequest r;
    if (selectedDimension_) {
        for (const auto& c : doc_.constraints())
            if (c.id == selectedDimension_) {
                r.piece = c.p1;
                r.existing = c.id;
                r.value = c.value;
                r.radius = c.type == ConstraintType::Radius;
                r.kind = c.type;
                if (c.type == ConstraintType::PairDistance || c.type == ConstraintType::Angle) {
                    r.piece2 = c.p2;
                    r.ref1 = c.r1;
                    r.ref2 = c.r2;
                    r.axis = c.axis;
                }
            }
    } else if (const Primitive* p = doc_.findPrimitive(selectedPrimitive_)) {
        const auto kind = dimensionKindFor(*p);
        if (!kind) return;
        r.piece = p->id;
        r.radius = *kind == ConstraintType::Radius;
        r.kind = *kind;
        r.value = roundDimension(measuredValue(*p, *kind));
        for (const auto& c : doc_.constraints())
            if (c.type == *kind && c.p1 == p->id) {
                r.existing = c.id;
                r.value = c.value;
            }
    }
    if (r.piece) dimensionRequest_ = r;
}

std::optional<InkController::DimensionRequest> InkController::takeDimensionRequest() {
    auto r = dimensionRequest_;
    dimensionRequest_.reset();
    return r;
}

InkController::DimensionResult InkController::setDimension(PrimitiveId piece, double value) {
    const Primitive* p = doc_.findPrimitive(piece);
    if (!p) return DimensionResult::Invalid;
    const auto kind = dimensionKindFor(*p);
    if (!kind) return DimensionResult::Invalid;
    Constraint k;
    k.type = *kind;
    k.p1 = piece;
    return applyDimension(k, value);
}

InkController::DimensionResult InkController::setPairDimension(const DimensionRequest& r, double value) {
    const Primitive* a = doc_.findPrimitive(r.piece);
    const Primitive* b = doc_.findPrimitive(r.piece2);
    if (!a || !b) return DimensionResult::Invalid;
    Constraint k;
    k.type = r.kind;
    k.p1 = r.piece;
    k.p2 = r.piece2;
    k.r1 = r.ref1;
    k.r2 = r.ref2;
    k.axis = r.axis;
    return applyDimension(k, value);
}

InkController::DimensionResult InkController::applyDimension(Constraint proto, double value) {
    cancel();
    if (!(value > 0) || !std::isfinite(value) || !doc_.findPrimitive(proto.p1)) return DimensionResult::Invalid;
    if (proto.type == ConstraintType::Angle && value >= 180.0) return DimensionResult::Invalid;
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    ConstraintId id = 0;
    for (auto& k : c)
        if (sameConstraint(k, proto)) {
            k.value = value;
            k.driven = false;
            if (proto.type == ConstraintType::PairDistance) {
                k.r1 = proto.r1;  // picked again: what was picked now
                k.r2 = proto.r2;
                k.axis = proto.axis;
            }
            id = k.id;
        }
    if (!id) {
        Constraint k = proto;
        k.id = doc_.newConstraintId();
        k.value = value;
        const double gap = std::max(dimensionTextMm * 2.5, 5.0);
        if (k.p2) {
            k.dimOffset = defaultPairOffset(k, g, gap);
        } else {
            // Drawn on the side away from the rest of its shape.
            const Primitive* p = doc_.findPrimitive(k.p1);
            Rect shape;
            for (const auto& sc : shapeConstraints(c, k.p1))
                for (PrimitiveId q : {sc.p1, sc.p2})
                    if (const Primitive* qp = doc_.findPrimitive(q)) shape.addRect(bounds(*qp));
            if (shape.empty()) shape = bounds(*p);
            const Vec2 centre{0.5 * (shape.minX + shape.maxX), 0.5 * (shape.minY + shape.maxY)};
            k.dimOffset = defaultDimensionOffset(*p, k.type, centre, gap);
        }
        id = k.id;
        c.push_back(k);
    }
    // The geometry has to fit: solve the shape, and refuse if it can't be met.
    SolveOptions so;
    so.maxIterations = 100;
    const SolveResult r = solveConstraints(g, shapeConstraints(c, proto.p1), so);
    double err = 0;
    for (const auto& k : c)
        if (k.id == id) err = constraintError(g, k);
    lastSolve_ = r;
    if (!r.converged || err > 1e-3) return DimensionResult::Conflict;
    commitGeometry("Dimension", std::move(g), std::move(c));
    return DimensionResult::Ok;
}

bool InkController::canStartPairDimension() const {
    return selectedPrimitive_ && doc_.findPrimitive(selectedPrimitive_) && tool_ == Tool::Select;
}

void InkController::startPairDimension() {
    if (!canStartPairDimension()) return;
    pickFor_ = PickFor::Dimension;
    pairFirstId_ = selectedPrimitive_;
    pairFirstRef_ = lastHandleId_ == selectedPrimitive_ ? lastHandleRef_ : PointRef::Whole;
    changes_ |= kChangeSelection;
}

void InkController::cancelPairDimension() {
    if (!pairFirstId_) return;
    pairFirstId_ = 0;
    pickFor_ = PickFor::Dimension;
    changes_ |= kChangeSelection;
}

void InkController::pickSecond(PrimitiveId id, PointRef ref) {
    const Primitive* a = doc_.findPrimitive(pairFirstId_);
    const Primitive* b = doc_.findPrimitive(id);
    const PrimitiveId firstId = pairFirstId_;
    const PointRef firstRef = pairFirstRef_;
    const PickFor purpose = pickFor_;
    if (purpose == PickFor::Axis) {
        pickAxis(id);
        return;
    }
    if (purpose == PickFor::Mirror) {
        pairFirstId_ = 0;
        pickFor_ = PickFor::Dimension;
        changes_ |= kChangeSelection;
        mirrorResult_ = mirrorSelectedAcross(id);
        return;
    }
    pairFirstId_ = 0;
    pickFor_ = PickFor::Dimension;
    changes_ |= kChangeSelection;
    if (!a || !b) return;
    if (purpose == PickFor::Constrain) {
        pickConstrainSecond(firstId, firstRef, id, ref);
        return;
    }
    const auto kind = pairDimensionKind(*a, firstRef, *b, ref);
    if (!kind) return;
    DimensionRequest r;
    r.piece = firstId;
    r.piece2 = id;
    r.ref1 = normalisePick(*a, firstRef);
    r.ref2 = normalisePick(*b, ref);
    r.kind = *kind;
    const bool pointA = r.ref1 != PointRef::Whole || a->kind != PrimitiveKind::Line;
    const bool pointB = r.ref2 != PointRef::Whole || b->kind != PrimitiveKind::Line;
    if (*kind == ConstraintType::PairDistance && pointA && pointB) r.axis = defaultAxis(pointOf(*a, r.ref1), pointOf(*b, r.ref2));
    Constraint probe;
    probe.type = r.kind;
    probe.p1 = r.piece;
    probe.p2 = r.piece2;
    probe.r1 = r.ref1;
    probe.r2 = r.ref2;
    probe.axis = r.axis;
    r.value = roundDimension(pairMeasure(*a, *b, probe));
    for (const auto& k : doc_.constraints())
        if (sameConstraint(k, probe)) {
            r.existing = k.id;
            r.value = k.value;
        }
    selectedPrimitive_ = 0;
    dimensionRequest_ = r;
}

bool InkController::cycleDimensionAxis(ConstraintId id) {
    cancel();
    std::vector<Constraint> c = doc_.constraints();
    for (auto& k : c) {
        if (k.id != id || k.type != ConstraintType::PairDistance) continue;
        const Primitive* a = doc_.findPrimitive(k.p1);
        const Primitive* b = doc_.findPrimitive(k.p2);
        if (!a || !b) return false;
        const bool lineA = a->kind == PrimitiveKind::Line && k.r1 == PointRef::Whole;
        const bool lineB = b->kind == PrimitiveKind::Line && k.r2 == PointRef::Whole;
        if (lineA || lineB) return false;  // only between two points
        k.axis = static_cast<std::uint8_t>((k.axis + 1) % 3);
        // Holds the size it has that way now (nothing moves); a reference one just changes.
        if (!k.driven) k.value = pairMeasure(*a, *b, k);
        if (!(k.value > 1e-9)) {
            k.axis = static_cast<std::uint8_t>((k.axis + 1) % 3);  // zero that way: skip it
            k.value = k.driven ? k.value : pairMeasure(*a, *b, k);
        }
        commitGeometry("Dimension direction", doc_.geometry(), std::move(c));
        return true;
    }
    return false;
}

bool InkController::flipDimensionAngle(ConstraintId id) {
    cancel();
    std::vector<Constraint> c = doc_.constraints();
    for (auto& k : c) {
        if (k.id != id || k.type != ConstraintType::Angle) continue;
        k.supplement = !k.supplement;
        k.value = 180.0 - k.value;  // the same lines: the other angle between them
        commitGeometry("Other angle", doc_.geometry(), std::move(c));
        return true;
    }
    return false;
}

bool InkController::selectedIsConstruction() const {
    std::vector<PrimitiveId> ids = selectedPieces_;
    if (selectedPrimitive_) ids.push_back(selectedPrimitive_);
    if (ids.empty()) return false;
    for (PrimitiveId id : ids) {
        const Primitive* p = doc_.findPrimitive(id);
        if (!p || !p->construction) return false;
    }
    return true;
}

bool InkController::toggleConstructionSelected() {
    std::vector<PrimitiveId> ids = selectedPieces_;
    if (selectedPrimitive_) ids.push_back(selectedPrimitive_);
    if (ids.empty()) return false;
    const bool to = !selectedIsConstruction();
    cancel();
    std::vector<Primitive> g = doc_.geometry();
    for (auto& p : g)
        if (std::find(ids.begin(), ids.end(), p.id) != ids.end()) p.construction = to;
    commitGeometry(to ? "Construction" : "Not construction", std::move(g), doc_.constraints());
    changes_ |= kChangeSelection;
    return true;
}

bool InkController::deleteDimension(ConstraintId id) {
    cancel();
    std::vector<Constraint> c = doc_.constraints();
    const auto it = std::find_if(c.begin(), c.end(), [&](const Constraint& k) { return k.id == id && isDimension(k.type); });
    if (it == c.end()) return false;
    c.erase(it);
    commitGeometry("Delete dimension", doc_.geometry(), std::move(c));
    if (selectedDimension_ == id) selectedDimension_ = 0;
    changes_ |= kChangeSelection;
    return true;
}

bool InkController::toggleDimensionDriven(ConstraintId id) {
    cancel();
    std::vector<Constraint> c = doc_.constraints();
    for (auto& k : c) {
        if (k.id != id || !isDimension(k.type)) continue;
        if (k.driven) {
            // Back to driving: it holds the size the geometry has now (nothing moves).
            k.value = measuredDimension(k, doc_.geometry());
            k.driven = false;
        } else {
            k.driven = true;
        }
        commitGeometry(k.driven ? "Driven dimension" : "Driving dimension", doc_.geometry(), std::move(c));
        return true;
    }
    return false;
}

}  // namespace pensketch
