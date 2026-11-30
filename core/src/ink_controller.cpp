#include "pensketch/ink_controller.h"
#include "pensketch/undo.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

#include "pensketch/dimension.h"
#include "pensketch/hit_test.h"
#include "pensketch/spline.h"

namespace pensketch {

StrokePoint InkController::toPoint(const PenEvent& e) const {
    StrokePoint p;
    p.pos = e.pos;
    p.timeMs = e.timeMs - strokeStartMs_;
    p.pressure = e.hasPressure ? e.pressure : 0.5;
    p.tiltX = e.hasTilt ? e.tiltX : 0.0;
    p.tiltY = e.hasTilt ? e.tiltY : 0.0;
    return p;
}

void InkController::updateState(const PenEvent& e, bool contact) {
    state_.inRange = true;
    state_.inContact = contact;
    state_.kind = e.kind;
    state_.pos = e.pos;
    state_.pressure = contact ? (e.hasPressure ? e.pressure : 0.5) : 0.0;
    state_.tiltX = e.tiltX;
    state_.tiltY = e.tiltY;
    state_.hasPressure = e.hasPressure;
    state_.hasTilt = e.hasTilt;
    state_.eraser = e.eraser;
    state_.buttons = e.buttons;
    const bool barrel = e.kind == PointerKind::Pen && (e.buttons & kButtonBarrel) && !e.eraser;
    if (barrel != barrelHeld_) {
        barrelHeld_ = barrel;
        changes_ |= kChangeSelection;  // the shown tool changed
    }
    changes_ |= kChangePenState;
    if (e.eraser || mode_ == Mode::Erasing || tool_ == Tool::Erase) changes_ |= kChangeEraser;
}

std::optional<Vec2> InkController::eraserCursor() const {
    if (mode_ == Mode::Erasing) return lastErasePos_;
    if (state_.inRange && (state_.eraser || (tool_ == Tool::Erase && state_.kind != PointerKind::Touch)))
        return state_.pos;
    return std::nullopt;
}

void InkController::handle(const PenEvent& e) {
    lastEventMs_ = e.timeMs;
    // Palm rejection: fingers never interrupt the pen, and are ignored
    // entirely unless touch drawing is switched on.
    if (e.kind == PointerKind::Touch) {
        const bool editing = (mode_ == Mode::Dragging && activeKind_ == PointerKind::Touch) ||
                             (mode_ == Mode::Idle && e.action == PenAction::Down && !penInRange_ && handleAt(e.pos));
        if (!editing && (!touchDraws || penInRange_)) return;
        if (mode_ != Mode::Idle && activeKind_ != PointerKind::Touch) return;
    }
    // A second contact while one is active is ignored (one stroke at a time).
    const bool isActive = mode_ != Mode::Idle && e.pointerId == activePointer_ &&
                          e.kind == activeKind_;
    if (mode_ != Mode::Idle && !isActive) {
        if (e.kind == PointerKind::Pen && activeKind_ == PointerKind::Touch) {
            // The pen arrived while a finger was drawing: the pen wins.
            abort();
        } else {
            return;
        }
    }

    switch (e.action) {
        case PenAction::HoverEnter:
        case PenAction::Hover:
            if (e.kind == PointerKind::Pen) penInRange_ = true;
            if (mode_ != Mode::Idle) finish();  // missed the Up; close the stroke
            updateState(e, false);
            break;

        case PenAction::HoverLeave:
            if (e.kind == PointerKind::Pen) penInRange_ = false;
            if (mode_ != Mode::Idle) finish();
            if (barrelHeld_) {
                barrelHeld_ = false;
                changes_ |= kChangeSelection;
            }
            if (state_.eraser) changes_ |= kChangeEraser;
            state_.inRange = false;
            state_.inContact = false;
            changes_ |= kChangePenState;
            break;

        case PenAction::Down:
            if (e.kind == PointerKind::Pen) penInRange_ = true;
            if (mode_ != Mode::Idle) finish();
            updateState(e, true);
            barrelBegin(e);
            begin(e);
            break;

        case PenAction::Move:
            if (mode_ != Mode::Idle) {
                updateState(e, true);
                extend(e);
            } else {
                // Movement without contact (e.g. a mouse not pressed): just readout.
                updateState(e, false);
            }
            break;

        case PenAction::Up:
            if (mode_ != Mode::Idle) {
                extend(e);
                finish();
            }
            updateState(e, false);
            if (e.kind != PointerKind::Pen) state_.inRange = e.kind == PointerKind::Mouse;
            break;

        case PenAction::Cancel:
            if (mode_ != Mode::Idle) abort();
            state_.inContact = false;
            changes_ |= kChangePenState;
            break;
    }
}

void InkController::begin(const PenEvent& e) {
    activePointer_ = e.pointerId;
    activeKind_ = e.kind;
    strokeStartMs_ = e.timeMs;
    if (e.eraser || tool_ == Tool::Erase) {
        mode_ = Mode::Erasing;
        erased_.clear();
        lastErasePos_ = e.pos;
        eraseAlong(e.pos, e.pos);
        changes_ |= kChangeEraser;
    } else if (tool_ == Tool::Select && handleAt(e.pos)) {
        const auto h = hitHandle(doc_.geometry(), e.pos, handleRadiusMm, selectedPrimitive_);
        mode_ = Mode::Dragging;
        dragBeforeG_ = doc_.geometry();
        dragBeforeC_ = doc_.constraints();
        drag_.emplace(doc_.geometry(), doc_.constraints(), *h, e.pos);
        drag_->setSnap(cont.snapMm, snapDrag);
        changes_ |= kChangeSelection;
    } else if (tool_ == Tool::Select && renderedDimensionsAt(e.pos)) {
        // Press on a dimension's text: drag it (a tap selects it).
        mode_ = Mode::DraggingDimension;
        dragDimension_ = *hitDimension(doc_.constraints(), doc_.geometry(), e.pos, dimensionTextMm, handleRadiusMm * 0.3);
        dragDimensionBefore_ = doc_.constraints();
    } else if (tool_ == Tool::Select && hitTextAt(e.pos) &&
               !hitPrimitive(doc_.geometry(), e.pos, handleRadiusMm * 0.5)) {
        // Press on a text: drag it (a tap selects it).
        mode_ = Mode::DraggingText;
        dragText_ = *hitTextAt(e.pos);
        dragTextGrab_ = e.pos;
        dragTextBefore_ = doc_.texts();
    } else if (tool_ == Tool::Select) {
        mode_ = Mode::Lassoing;
        lasso_.assign(1, e.pos);
        changes_ |= kChangeSelection;
    } else {
        mode_ = Mode::Drawing;
        active_ = Stroke{};
        active_.style = style;
        active_.construction = constructionMode && tool_ == Tool::Draw;
        active_.points.push_back(toPoint(e));
        changes_ |= kChangeActiveStroke;
    }
}

void InkController::extend(const PenEvent& e) {
    if (mode_ == Mode::Drawing) {
        const StrokePoint p = toPoint(e);
        const StrokePoint& last = active_.points.back();
        if (p.pos == last.pos) {
            // Same place: keep the firmer pressure, don't add a point.
            if (p.pressure > last.pressure) active_.points.back().pressure = p.pressure;
        } else {
            active_.points.push_back(p);
        }
        changes_ |= kChangeActiveStroke;
    } else if (mode_ == Mode::Erasing) {
        eraseAlong(lastErasePos_, e.pos);
        changes_ |= kChangeEraser;
    } else if (mode_ == Mode::Lassoing) {
        if (lasso_.empty() || lasso_.back() != e.pos) lasso_.push_back(e.pos);
        changes_ |= kChangeSelection;
    } else if (mode_ == Mode::DraggingDimension) {
        std::vector<Constraint> c = doc_.constraints();
        for (auto& k : c)
            if (k.id == dragDimension_) moveDimension(k, doc_.geometry(), e.pos);
        doc_.setGeometry(doc_.geometry(), std::move(c));
        changes_ |= kChangeDocument;
    } else if (mode_ == Mode::DraggingText) {
        std::vector<TextItem> t = dragTextBefore_;
        const Vec2 d = e.pos - dragTextGrab_;
        for (auto& x : t)
            if (x.id == dragText_) {
                if (x.attachedTo) x.attachedTo->offset = x.attachedTo->offset + d;
                else x.anchor = x.anchor + d;
            }
        doc_.setTexts(std::move(t));
        changes_ |= kChangeDocument;
    } else if (mode_ == Mode::Dragging && drag_) {
        drag_->moveTo(e.pos);
        if (drag_->moved()) {
            doc_.setGeometry(drag_->geometry(), doc_.constraints());
            changes_ |= kChangeDocument;
        }
    }
}

void InkController::eraseAlong(Vec2 a, Vec2 b) {
    std::vector<StrokeId> ids = strokesHitByEraser(doc_, a, b, eraserRadiusMm, curve);
    // Touching fitted geometry erases the stroke it came from.
    for (const auto& p : doc_.geometry())
        if (eraserHitsPrimitive(p, a, b, eraserRadiusMm)) {
            if (std::find(ids.begin(), ids.end(), p.source) == ids.end()) ids.push_back(p.source);
            for (StrokeId s : p.alsoFrom)
                if (std::find(ids.begin(), ids.end(), s) == ids.end()) ids.push_back(s);
        }
    for (StrokeId id : ids) {
        if (auto removed = doc_.remove(id)) {
            erased_.push_back(std::move(*removed));
            changes_ |= kChangeDocument;
        }
    }
    if (!ids.empty()) dropStaleState();
    lastErasePos_ = b;
}

void InkController::finish() {
    if (mode_ == Mode::Drawing && tool_ == Tool::Text) {
        const bool tap = !active_.points.empty() && active_.bounds().width() <= tapMaxMm &&
                         active_.bounds().height() <= tapMaxMm;
        if (tap && writing_.empty()) {
            // Nothing being written: a tap asks for a text box (or to edit the text there).
            const Vec2 p = active_.points.front().pos;
            TextEditRequest r;
            r.at = p;
            if (auto id = hitTextAt(p)) {
                r.edit = *id;
                r.at = textAnchor(*doc_.findText(*id));
            }
            editRequest_ = r;
        } else if (!active_.points.empty()) {
            // Part of the writing (a dot over an i is a tap too).
            if (recognized_) {
                recognized_ = false;  // more writing: guess again after the next pause
                candidates_.clear();
            }
            writing_.push_back(std::move(active_));
            lastWriteMs_ = lastEventMs_;
        }
        active_ = Stroke{};
        changes_ |= kChangeActiveStroke | kChangeText;
    } else if (mode_ == Mode::Drawing) {
        const bool tap = !active_.points.empty() &&
                         distance(active_.points.front().pos, active_.points.back().pos) <= tapMaxMm &&
                         active_.bounds().width() <= tapMaxMm && active_.bounds().height() <= tapMaxMm;
        if (tap && (!suggestions_.empty() || !suggestions3d_.empty()) && toggleSuggestionAt(active_.points.front().pos)) {
            active_.points.clear();  // the tap was for a label, not ink
        }
        lastJoin_.reset();
        if (!active_.points.empty() && autoJoin && !tap && autoJoinStroke()) active_.points.clear();
        if (!active_.points.empty()) {
            undo_.execute(std::make_unique<AddStrokeCommand>(std::move(active_)), doc_);
            changes_ |= kChangeDocument;
        }
        active_ = Stroke{};
        changes_ |= kChangeActiveStroke;
    } else if (mode_ == Mode::Erasing) {
        if (!erased_.empty())
            undo_.pushApplied(std::make_unique<EraseStrokesCommand>(std::move(erased_)));
        erased_.clear();
        changes_ |= kChangeEraser;
    } else if (mode_ == Mode::Lassoing) {
        finishLasso();
    } else if (mode_ == Mode::DraggingDimension) {
        const bool moved = !(doc_.constraints() == dragDimensionBefore_);
        if (moved)
            undo_.pushApplied(std::make_unique<GeometryCommand>("Move dimension", doc_.geometry(), dragDimensionBefore_,
                                                                doc_.geometry(), doc_.constraints()));
        selectedDimension_ = dragDimension_;
        selectedPrimitive_ = 0;
        selectedText_ = 0;
        lassoTexts_.clear();
        selection_.clear();
        dragDimension_ = 0;
        changes_ |= kChangeSelection | (moved ? kChangeDocument : 0u);
    } else if (mode_ == Mode::DraggingText) {
        const bool moved = !(doc_.texts() == dragTextBefore_);
        if (moved) undo_.pushApplied(std::make_unique<TextCommand>("Move text", dragTextBefore_, doc_.texts()));
        selectedText_ = dragText_;
        selectedPrimitive_ = 0;
        selection_.clear();
        dragText_ = 0;
        changes_ |= kChangeSelection | (moved ? kChangeDocument : 0u);
    } else if (mode_ == Mode::Dragging && drag_) {
        const PrimitiveId id = drag_->handle().id;
        if (drag_->moved()) {
            drag_->finish();
            std::vector<Primitive> g = drag_->geometry();
            std::vector<Constraint> c = doc_.constraints();
            // Snapped point on point: join it there; snapped to a relation
            // (parallel, tangent, equal...): hold it. In the same undo step.
            bool added = false;
            for (auto k : drag_->snapConstraints()) {
                bool dup = false;
                for (const auto& x : c) dup = dup || sameConstraint(x, k);
                // Horizontal and vertical don't go together on one line.
                for (const auto& x : c)
                    dup = dup || ((k.type == ConstraintType::Horizontal || k.type == ConstraintType::Vertical) &&
                                  (x.type == ConstraintType::Horizontal || x.type == ConstraintType::Vertical) &&
                                  x.p1 == k.p1);
                if (dup) continue;
                k.id = doc_.newConstraintId();
                c.push_back(k);
                added = true;
            }
            if (added) solveConstraints(g, shapeConstraints(c, id));
            // The pieces that moved: what "Suggest" looks at next.
            lastChanged_.clear();
            for (const auto& p : g)
                if (const auto it = std::find_if(dragBeforeG_.begin(), dragBeforeG_.end(), [&](const Primitive& q) { return q.id == p.id; }); it == dragBeforeG_.end() || !(*it == p)) lastChanged_.push_back(p.id);
            doc_.setGeometry(g, c);
            undo_.pushApplied(std::make_unique<GeometryCommand>("Move", dragBeforeG_, dragBeforeC_,
                                                                doc_.geometry(), doc_.constraints()));
            changes_ |= kChangeDocument;
            if (suggestAfterEdits) suggestFor(lastChanged_);
        }
        activeControl_ = drag_->handle().kind == HandleKind::Control ? drag_->handle().index : -1;
        if (!drag_->moved()) {
            // A tap on a handle names a point: an end, a line's middle, a centre.
            const HandleKind k = drag_->handle().kind;
            const PointRef ref = k == HandleKind::Start ? PointRef::Start
                                 : k == HandleKind::End ? PointRef::End
                                 : (k == HandleKind::Middle || k == HandleKind::Centre) ? PointRef::Centre
                                                                                        : PointRef::Whole;
            if (pickingSecond()) {
                pickSecond(id, ref);
                drag_.reset();
                mode_ = Mode::Idle;
                return;
            }
            lastHandleId_ = id;
            lastHandleRef_ = ref;
        }
        selectedPrimitive_ = id;  // a drag (or a tap on a handle) selects the piece
        selection_.clear();
        drag_.reset();
        changes_ |= kChangeSelection;
    }
    mode_ = Mode::Idle;
}

bool InkController::autoJoinStroke() {
    if (doc_.geometry().empty()) return false;
    std::vector<Primitive> geom = doc_.geometry();
    std::vector<Constraint> cons = doc_.constraints();
    auto c = continueStroke(geom, active_, [this] { return doc_.newPrimitiveId(); }, cont, fit);
    if (!c) return false;
    for (auto& p : c->primitives) p.construction = active_.construction;
    // The stroke first (it gets its id), then the geometry: one undo step.
    auto add = std::make_unique<AddStrokeCommand>(std::move(active_));
    add->apply(doc_);
    const StrokeId id = add->strokeId();
    for (auto p : c->primitives) {
        p.source = id;
        geom.push_back(p);
    }
    for (auto k : c->constraints) {
        k.id = doc_.newConstraintId();
        cons.push_back(k);
    }
    auto g = std::make_unique<GeometryCommand>("Join", doc_.geometry(), doc_.constraints(), geom, cons);
    g->apply(doc_);
    std::vector<std::unique_ptr<Command>> parts;
    parts.push_back(std::move(add));
    parts.push_back(std::move(g));
    undo_.pushApplied(std::make_unique<CompositeCommand>("Draw", std::move(parts)));
    lastJoin_ = std::move(c);
    changes_ |= kChangeDocument;
    return true;
}

std::optional<Snap> InkController::dragSnap() const {
    if (mode_ != Mode::Dragging || !drag_) return std::nullopt;
    return drag_->snap();
}

bool InkController::canDeleteControlPoint() const {
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    return p && canRemoveControlPoint(*p, activeControl_);
}

bool InkController::deleteControlPoint() {
    cancel();
    if (!canDeleteControlPoint()) return false;
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    if (!removeControlPoint(g, selectedPrimitive_, activeControl_)) return false;
    solveConstraints(g, shapeConstraints(c, selectedPrimitive_));
    commitGeometry("Delete point", std::move(g), std::move(c));
    activeControl_ = -1;
    changes_ |= kChangeSelection;
    return true;
}

bool InkController::addControlPoint() {
    cancel();
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    if (!p || p->kind != PrimitiveKind::Spline) return false;
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    if (!pensketch::addControlPoint(g, selectedPrimitive_)) return false;
    commitGeometry("Add point", std::move(g), std::move(c));
    activeControl_ = -1;
    changes_ |= kChangeSelection;
    return true;
}

std::vector<Vec2> InkController::snapTargets() const {
    std::vector<Vec2> out;
    if (!autoJoin || tool_ != Tool::Draw || doc_.geometry().empty()) return out;
    if (mode_ == Mode::Drawing && !active_.points.empty()) {
        if (auto e = nearestEnd(doc_.geometry(), active_.points.front().pos, cont.snapMm)) out.push_back(e->pos);
    } else if (mode_ != Mode::Idle || !state_.inRange || state_.eraser) {
        return out;
    }
    if (auto e = nearestEnd(doc_.geometry(), state_.pos, cont.snapMm))
        if (out.empty() || distance(out.front(), e->pos) > 1e-9) out.push_back(e->pos);
    return out;
}

void InkController::finishLasso() {
    Rect box;
    for (Vec2 v : lasso_) box.add(v);
    const bool tap = box.width() <= tapMaxMm && box.height() <= tapMaxMm;
    if (tap) {
        tapAt(lasso_.front());
    } else {
        selection_ = strokesInLasso(doc_, lasso_);
        selectedPrimitive_ = 0;
        // Pieces wholly inside the lasso.
        selectedPieces_.clear();
        if (lasso_.size() >= 3)
            for (const auto& p : doc_.geometry()) {
                bool inside = true;
                for (int i = 0; i <= 16 && inside; ++i) inside = pointInPolygon(pointAt(p, i / 16.0), lasso_);
                if (inside) selectedPieces_.push_back(p.id);
            }
        if (selectedPieces_.size() == 1) {
            selectedPrimitive_ = selectedPieces_.front();
            selectedPieces_.clear();
        }
        // Texts wholly inside the lasso.
        lassoTexts_.clear();
        selectedText_ = 0;
        if (lasso_.size() >= 3)
            for (const auto& t : doc_.texts()) {
                const Rect b = textBox(t);
                if (pointInPolygon({b.minX, b.minY}, lasso_) && pointInPolygon({b.maxX, b.maxY}, lasso_) &&
                    pointInPolygon({b.minX, b.maxY}, lasso_) && pointInPolygon({b.maxX, b.minY}, lasso_))
                    lassoTexts_.push_back(t.id);
            }
        if (lassoTexts_.size() == 1 && selectedPieces_.empty() && !selectedPrimitive_ && selection_.empty()) {
            selectedText_ = lassoTexts_.front();
            lassoTexts_.clear();
        }
    }
    lasso_.clear();
    changes_ |= kChangeSelection;
}

void InkController::abort() {
    if (mode_ == Mode::Drawing) {
        active_ = Stroke{};
        changes_ |= kChangeActiveStroke;
    } else if (mode_ == Mode::Erasing) {
        // The platform withdrew the contact: put erased strokes back.
        for (auto it = erased_.rbegin(); it != erased_.rend(); ++it) doc_.restore(*it);
        if (!erased_.empty()) changes_ |= kChangeDocument;
        erased_.clear();
        changes_ |= kChangeEraser;
    } else if (mode_ == Mode::Lassoing) {
        lasso_.clear();
        changes_ |= kChangeSelection;
    } else if (mode_ == Mode::DraggingDimension) {
        doc_.setGeometry(doc_.geometry(), dragDimensionBefore_);
        dragDimension_ = 0;
        changes_ |= kChangeDocument;
    } else if (mode_ == Mode::DraggingText) {
        doc_.setTexts(dragTextBefore_);
        dragText_ = 0;
        changes_ |= kChangeDocument;
    } else if (mode_ == Mode::Dragging) {
        if (drag_ && drag_->moved()) {
            doc_.setGeometry(dragBeforeG_, dragBeforeC_);
            changes_ |= kChangeDocument;
        }
        drag_.reset();
    }
    mode_ = Mode::Idle;
}

void InkController::cancel() {
    if (mode_ == Mode::Drawing || mode_ == Mode::Lassoing) {
        abort();
    } else if (mode_ == Mode::Erasing || mode_ == Mode::Dragging || mode_ == Mode::DraggingText ||
               mode_ == Mode::DraggingDimension) {
        finish();  // keep what was erased (or where it was dragged), as one undo step
    }
}

bool InkController::undo() {
    cancel();
    const bool ok = undo_.undo(doc_);
    if (ok) {
        changes_ |= kChangeDocument;
        dismissSuggestions();
        dropStaleState();
    }
    return ok;
}

bool InkController::redo() {
    cancel();
    const bool ok = undo_.redo(doc_);
    if (ok) {
        changes_ |= kChangeDocument;
        dismissSuggestions();
        dropStaleState();
    }
    return ok;
}

void InkController::clear() {
    cancel();
    if (doc_.empty()) return;
    undo_.execute(std::make_unique<ClearCommand>(), doc_);
    changes_ |= kChangeDocument;
    dismissSuggestions();
    dropStaleState();
}

void InkController::setTool(Tool t) {
    barrelReturn_.reset();  // chosen on purpose: it stays
    if (t == tool_) return;
    cancel();
    pairFirstId_ = 0;
    if (tool_ == Tool::Text && !writing_.empty()) {
        // Leaving the Text tool: unrecognized writing stays as sketch ink.
        if (recognized_ && !candidates_.empty()) acceptWriting(0);
        else writingToInk();
    }
    tool_ = t;
    if (t != Tool::Select) {
        selectedText_ = 0;
        lassoTexts_.clear();
        selectedDimension_ = 0;
    }
    if (t != Tool::Select) {
        selectedPrimitive_ = 0;
        selectedPieces_.clear();
    }
    changes_ |= kChangeSelection;
}

void InkController::barrelBegin(const PenEvent& e) {
    if (e.kind != PointerKind::Pen || e.eraser) return;
    if (e.buttons & kButtonBarrel) {
        // The barrel button held as the tip touches: this stroke selects.
        if (tool_ != Tool::Select && !(tool_ == Tool::Text && !writing_.empty())) {
            barrelReturn_ = tool_;
            tool_ = Tool::Select;
            changes_ |= kChangeSelection;
        }
    } else if (barrelReturn_ && !onSomething(e.pos)) {
        // Selected with the barrel, now the plain tip on empty space: back to
        // the tool (drawing straight away), dropping the selection.
        const Tool t = *barrelReturn_;
        setTool(t);
    }
}

bool InkController::somethingSelected() const {
    return !selection_.empty() || selectedPrimitive_ || !selectedPieces_.empty() || selectedText_ ||
           !lassoTexts_.empty() || selectedDimension_ || pairFirstId_ || dimensionRequest_ || editRequest_ ||
           constrainRequest_;
}

bool InkController::onSomething(Vec2 p) const {
    return pairFirstId_ || handleAt(p) || renderedDimensionsAt(p) || hitTextAt(p) ||
           hitPrimitive(doc_.geometry(), p, handleRadiusMm * 0.5);
}

void InkController::settleBarrel() {
    // Selecting with the barrel, and nothing is selected any more (tapped
    // empty space, deleted it...): back to the tool.
    if (barrelReturn_ && mode_ == Mode::Idle && !somethingSelected()) setTool(*barrelReturn_);
}

bool InkController::isSelected(StrokeId id) const {
    return std::find(selection_.begin(), selection_.end(), id) != selection_.end();
}

void InkController::clearSelection() {
    if (selection_.empty() && !selectedPrimitive_ && selectedPieces_.empty() && !selectedText_ && lassoTexts_.empty() &&
        !selectedDimension_)
        return;
    selectedDimension_ = 0;
    selection_.clear();
    selectedPrimitive_ = 0;
    selectedPieces_.clear();
    activeControl_ = -1;
    selectedText_ = 0;
    lassoTexts_.clear();
    changes_ |= kChangeSelection;
}

void InkController::selectPrimitive(PrimitiveId id) {
    selectedPrimitive_ = doc_.findPrimitive(id) ? id : 0;
    if (selectedPrimitive_) {
        selection_.clear();
        selectedDimension_ = 0;
    }
    changes_ |= kChangeSelection;
}

std::vector<Handle> InkController::handles() const {
    if (tool_ != Tool::Select) return {};
    return visibleHandles(doc_.geometry(), selectedPrimitive_);
}

bool InkController::handleAt(Vec2 p) const {
    return tool_ == Tool::Select && hitHandle(doc_.geometry(), p, handleRadiusMm, selectedPrimitive_).has_value();
}

bool InkController::tappableAt(Vec2 p) const {
    if (suggestionAt(p)) return true;
    if (tool_ != Tool::Select) return false;
    if (hitTextAt(p)) return true;
    if (constraintLabelsShown &&
        hitConstraintLabel(doc_.geometry(), doc_.constraints(), p, constraintLabelOffsetMm, constraintLabelRadiusMm))
        return true;
    return hitPrimitive(doc_.geometry(), p, handleRadiusMm).has_value();
}

bool InkController::tapAt(Vec2 p) {
    if ((!suggestions_.empty() || !suggestions3d_.empty()) && toggleSuggestionAt(p)) return true;
    if (tool_ != Tool::Select) return false;
    if (pickingSecond()) {
        if (auto pid = hitPrimitive(doc_.geometry(), p, handleRadiusMm)) pickSecond(*pid, PointRef::Whole);
        else cancelPairDimension();  // tapped nothing: stop
        return true;
    }
    if (constraintLabelsShown) {
        if (auto cid = hitConstraintLabel(doc_.geometry(), doc_.constraints(), p, constraintLabelOffsetMm,
                                          constraintLabelRadiusMm))
            return deleteConstraint(*cid);
    }
    changes_ |= kChangeSelection;
    selectedPieces_.clear();
    activeControl_ = -1;
    selectedText_ = 0;
    lassoTexts_.clear();
    selectedDimension_ = 0;
    if (auto pid = hitPrimitive(doc_.geometry(), p, handleRadiusMm)) {
        if (*pid == selectedPrimitive_) return cycleSelectedShape();  // a second tap steps its shape on
        lastHandleId_ = 0;  // the piece, not one of its points
        selectedPrimitive_ = *pid;
        selection_.clear();
        return true;
    }
    selectedPrimitive_ = 0;
    if (auto tid = hitTextAt(p)) {
        selectedText_ = *tid;
        selection_.clear();
        return true;
    }
    // Tap a stroke to add it to (or remove it from) the selection.
    const StrokeId id = nearestStroke(doc_, p, labelRadiusMm, curve);
    if (id) {
        auto it = std::find(selection_.begin(), selection_.end(), id);
        if (it == selection_.end()) selection_.push_back(id);
        else selection_.erase(it);
    } else {
        selection_.clear();
    }
    return id != 0;
}

void InkController::commitGeometry(const char* name, std::vector<Primitive> g, std::vector<Constraint> c) {
    undo_.execute(std::make_unique<GeometryCommand>(name, doc_.geometry(), doc_.constraints(), std::move(g),
                                                    std::move(c)),
                  doc_);
    changes_ |= kChangeDocument;
    dropStaleState();
}

std::vector<Vec2> InkController::inkOf(const Primitive& p) const {
    std::vector<Vec2> pts;
    for (const auto& s : doc_.strokes())
        if (p.from(s.id))
            for (const auto& q : s.points) pts.push_back(q.pos);
    return pts;
}

bool InkController::deleteSelectedPrimitive() {
    cancel();
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    if (!p) return false;
    std::vector<StrokeId> strokes{p->source};
    strokes.insert(strokes.end(), p->alsoFrom.begin(), p->alsoFrom.end());
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    removePrimitive(g, c, selectedPrimitive_);
    auto geom = std::make_unique<GeometryCommand>("Delete", doc_.geometry(), doc_.constraints(), g, c);
    geom->apply(doc_);
    // A stroke with nothing fitted from it any more goes too, or Clean up
    // would bring the piece back.
    std::vector<Document::Removed> removed;
    for (StrokeId s : strokes) {
        bool used = false;
        for (const auto& q : doc_.geometry()) used = used || q.from(s);
        if (!used && s)
            if (auto r = doc_.remove(s)) removed.push_back(std::move(*r));
    }
    std::vector<std::unique_ptr<Command>> parts;
    parts.push_back(std::move(geom));
    if (!removed.empty()) parts.push_back(std::make_unique<EraseStrokesCommand>(std::move(removed)));
    undo_.pushApplied(std::make_unique<CompositeCommand>("Delete", std::move(parts)));
    selectedPrimitive_ = 0;
    changes_ |= kChangeDocument | kChangeSelection;
    dropStaleState();
    return true;
}

bool InkController::canMergeSelected() const {
    return selectedPrimitive_ && mergeCandidate(doc_.geometry(), doc_.constraints(), selectedPrimitive_).has_value();
}

bool InkController::mergeSelected() {
    cancel();
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    if (!selectedPrimitive_ || !mergeWithNeighbour(g, c, selectedPrimitive_)) return false;
    solveConstraints(g, shapeConstraints(c, selectedPrimitive_));
    commitGeometry("Merge", std::move(g), std::move(c));
    return true;
}

bool InkController::toggleSelectedLineArc() {
    cancel();
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    if (!p) return false;
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    if (!toggleLineArc(g, c, selectedPrimitive_, inkOf(*p))) return false;
    solveConstraints(g, shapeConstraints(c, selectedPrimitive_));
    commitGeometry("Line/arc", std::move(g), std::move(c));
    return true;
}

ShapeKind InkController::nextShapeOfSelected() const {
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    return p ? nextShape(*p) : ShapeKind::None;
}

bool InkController::cycleSelectedShape() {
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    return p && setSelectedShape(nextShape(*p));
}

namespace {

// The strokes' points chained end to end (each turned round as needed),
// starting at the end nearest `near`, thinned to about every 0.5 mm.
std::vector<Vec2> chainedInk(std::vector<const Stroke*> strokes, Vec2 near) {
    std::vector<Vec2> pts;
    if (strokes.empty()) return pts;
    auto ends = [](const Stroke* s) { return std::make_pair(s->points.front().pos, s->points.back().pos); };
    // The first: the stroke end nearest `near`.
    std::size_t first = 0;
    bool rev = false;
    double best = 1e300;
    for (std::size_t i = 0; i < strokes.size(); ++i) {
        const auto [a, b] = ends(strokes[i]);
        if (distance(a, near) < best) { best = distance(a, near); first = i; rev = false; }
        if (distance(b, near) < best) { best = distance(b, near); first = i; rev = true; }
    }
    std::vector<const Stroke*> left = strokes;
    const Stroke* cur = left[first];
    left.erase(left.begin() + static_cast<std::ptrdiff_t>(first));
    while (cur) {
        std::vector<Vec2> q;
        for (const auto& p : cur->points) q.push_back(p.pos);
        if (rev) std::reverse(q.begin(), q.end());
        pts.insert(pts.end(), q.begin(), q.end());
        cur = nullptr;
        best = 1e300;
        std::size_t next = 0;
        for (std::size_t i = 0; i < left.size(); ++i) {
            const auto [a, b] = ends(left[i]);
            if (distance(a, pts.back()) < best) { best = distance(a, pts.back()); next = i; rev = false; }
            if (distance(b, pts.back()) < best) { best = distance(b, pts.back()); next = i; rev = true; }
        }
        if (!left.empty()) {
            cur = left[next];
            left.erase(left.begin() + static_cast<std::ptrdiff_t>(next));
        }
    }
    std::vector<Vec2> thin;
    for (Vec2 q : pts)
        if (thin.empty() || distance(thin.back(), q) >= 0.5) thin.push_back(q);
    if (!pts.empty() && distance(thin.back(), pts.back()) > 1e-9) thin.push_back(pts.back());
    return thin;
}

double polyLength(const std::vector<Vec2>& p) {
    double len = 0;
    for (std::size_t i = 1; i < p.size(); ++i) len += distance(p[i - 1], p[i]);
    return len;
}

// How a spline is fitted to ink: close enough to follow it, smooth enough
// not to follow the hand's wobble.
SplineFitOptions inkSplineOptions(double len, double jitterMm) {
    SplineFitOptions so;
    so.tolMm = std::max(jitterMm, 0.18);
    so.maxCtrl = std::clamp(static_cast<int>(len / 4.0), 6, 40);
    return so;
}

// Fits, then adds control points while some of the ink is still more than
// half a millimetre off (a tight bend the average hides).
SplineFit fitInkSpline(const std::vector<Vec2>& pts, SplineFitOptions so) {
    SplineFit f = fitSpline(pts, so);
    while (f.ctrl.size() >= 4 && f.maxErr > 0.5 && static_cast<int>(f.ctrl.size()) + 2 <= so.maxCtrl) {
        so.minCtrl = static_cast<int>(f.ctrl.size()) + 2;
        const SplineFit g = fitSpline(pts, so);
        if (g.ctrl.size() < 4 || g.maxErr >= f.maxErr) break;
        f = g;
    }
    return f;
}

}  // namespace

bool InkController::setSelectedShape(ShapeKind k) {
    cancel();
    const Primitive* p = doc_.findPrimitive(selectedPrimitive_);
    if (!p) return false;
    const PrimitiveId id = selectedPrimitive_;
    if (k == ShapeKind::Spline && p->hasEnds()) {
        // Back to the ink it was drawn as, in spline form: every piece Clean
        // up made from the same stroke(s), if they run end to end, becomes
        // one spline fitted to that ink.
        std::vector<StrokeId> strokes{p->source};
        strokes.insert(strokes.end(), p->alsoFrom.begin(), p->alsoFrom.end());
        std::vector<PrimitiveId> family;
        for (const auto& q : doc_.geometry()) {
            bool shares = false;
            for (StrokeId s : strokes) shares = shares || (s && q.from(s));
            if (shares && q.hasEnds()) family.push_back(q.id);
        }
        if (family.size() >= 2 && isChain(doc_.geometry(), doc_.constraints(), family)) {
            std::vector<Primitive> g = doc_.geometry();
            std::vector<Constraint> c = doc_.constraints();
            const auto sid = chainToSpline(g, c, family, inkOfAll(family), std::max(fit.jitterMm, 0.25));
            if (sid) {
                // Fitted again to the whole of the ink, end to end: an end held
                // only where it joins something else.
                Primitive* sp = nullptr;
                for (auto& q : g)
                    if (q.id == *sid) sp = &q;
                std::vector<const Stroke*> mine;
                for (StrokeId sidk : strokes)
                    if (const Stroke* st = doc_.find(sidk); st && st->points.size() >= 2) mine.push_back(st);
                if (sp && !mine.empty()) {
                    std::vector<Vec2> pts = chainedInk(mine, sp->a);
                    const double len = polyLength(pts);
                    SplineFitOptions so = inkSplineOptions(len, fit.jitterMm);
                    auto joinedAt = [&](PointRef r, bool tangentOnly) {
                        for (const auto& k2 : c) {
                            if (!k2.involves(*sid)) continue;
                            const bool here = (k2.p1 == *sid && k2.r1 == r) || (k2.p2 == *sid && k2.r2 == r);
                            if (here && (tangentOnly ? k2.type == ConstraintType::Tangent : true)) return true;
                        }
                        return false;
                    };
                    so.closed = sp->closed;
                    if (so.closed) {
                        if (pts.size() > 3 && distance(pts.front(), pts.back()) < 2.0) pts.pop_back();
                    } else {
                        so.start = joinedAt(PointRef::Start, false) ? sp->a : pts.front();
                        so.end = joinedAt(PointRef::End, false) ? sp->b : pts.back();
                        if (joinedAt(PointRef::Start, true)) so.startDir = tangentAt(*sp, PointRef::Start);
                        if (joinedAt(PointRef::End, true)) so.endDir = tangentAt(*sp, PointRef::End);
                    }
                    const SplineFit f = pts.size() >= 6 ? fitInkSpline(pts, so) : SplineFit{};
                    if (f.ctrl.size() >= 4) {
                        sp->ctrl = f.ctrl;
                        sp->syncEnds();
                    }
                }
                solveConstraints(g, shapeConstraints(c, *sid));
                commitGeometry("To spline", std::move(g), std::move(c));
                selectedPrimitive_ = *sid;
                selectedPieces_.clear();
                changes_ |= kChangeSelection;
                return true;
            }
        }
    }
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    if (!setShape(g, c, id, k, inkOf(*p), std::max(fit.jitterMm, k == ShapeKind::Spline ? 0.25 : 0.05))) return false;
    if (k != ShapeKind::None) solveConstraints(g, shapeConstraints(c, id));
    commitGeometry(k == ShapeKind::None ? "Back to ink" : "Change shape", std::move(g), std::move(c));
    if (k == ShapeKind::None) selectedPrimitive_ = 0;
    changes_ |= kChangeSelection;
    return true;
}

std::vector<Vec2> InkController::inkOfAll(const std::vector<PrimitiveId>& ids) const {
    std::vector<StrokeId> strokes;
    for (PrimitiveId id : ids)
        if (const Primitive* p = doc_.findPrimitive(id)) {
            strokes.push_back(p->source);
            strokes.insert(strokes.end(), p->alsoFrom.begin(), p->alsoFrom.end());
        }
    std::vector<Vec2> pts;
    for (const auto& s : doc_.strokes())
        if (std::find(strokes.begin(), strokes.end(), s.id) != strokes.end())
            for (const auto& q : s.points) pts.push_back(q.pos);
    return pts;
}

bool InkController::canConvertToSpline() const {
    return selectedPieces_.size() >= 2 && isChain(doc_.geometry(), doc_.constraints(), selectedPieces_);
}

bool InkController::convertSelectedToSpline() {
    cancel();
    if (!canConvertToSpline()) return false;
    std::vector<Primitive> g = doc_.geometry();
    std::vector<Constraint> c = doc_.constraints();
    const auto id = chainToSpline(g, c, selectedPieces_, inkOfAll(selectedPieces_), std::max(fit.jitterMm, 0.05));
    if (!id) return false;
    solveConstraints(g, shapeConstraints(c, *id));
    commitGeometry("Make spline", std::move(g), std::move(c));
    selectedPieces_.clear();
    selectedPrimitive_ = *id;
    selection_.clear();
    changes_ |= kChangeSelection;
    return true;
}

int InkController::removeSelectedConstraints() {
    cancel();
    if (!selectedPrimitive_) return 0;
    std::vector<Constraint> c = doc_.constraints();
    const int n = removeConstraintsOn(c, selectedPrimitive_);
    if (n > 0) commitGeometry("Remove constraints", doc_.geometry(), std::move(c));
    return n;
}

bool InkController::deleteConstraint(ConstraintId id) {
    cancel();
    std::vector<Constraint> c = doc_.constraints();
    if (!removeConstraint(c, id)) return false;
    commitGeometry("Delete constraint", doc_.geometry(), std::move(c));
    return true;
}

void InkController::selectAll() {
    selection_.clear();
    for (const auto& s : doc_.strokes()) selection_.push_back(s.id);
    changes_ |= kChangeSelection;
}

void InkController::dropStaleState() {
    const std::size_t before = selection_.size();
    selection_.erase(std::remove_if(selection_.begin(), selection_.end(),
                                    [&](StrokeId id) { return doc_.find(id) == nullptr; }),
                     selection_.end());
    if (selection_.size() != before) changes_ |= kChangeSelection;
    if (selectedPrimitive_ && !doc_.findPrimitive(selectedPrimitive_)) {
        selectedPrimitive_ = 0;
        changes_ |= kChangeSelection;
    }
    if (selectedDimension_) {
        bool found = false;
        for (const auto& c : doc_.constraints()) found = found || c.id == selectedDimension_;
        if (!found) {
            selectedDimension_ = 0;
            changes_ |= kChangeSelection;
        }
    }
    if (selectedText_ && !doc_.findText(selectedText_)) {
        selectedText_ = 0;
        changes_ |= kChangeSelection;
    }
    if (const Primitive* sp = doc_.findPrimitive(selectedPrimitive_);
        !sp || sp->kind != PrimitiveKind::Spline || activeControl_ >= static_cast<int>(sp->ctrl.size()))
        activeControl_ = -1;
    const std::size_t pBefore = selectedPieces_.size();
    selectedPieces_.erase(std::remove_if(selectedPieces_.begin(), selectedPieces_.end(),
                                         [&](PrimitiveId id) { return !doc_.findPrimitive(id); }),
                          selectedPieces_.end());
    if (selectedPieces_.size() != pBefore) changes_ |= kChangeSelection;
    const std::size_t sBefore = suggestions_.size();
    suggestions_.erase(std::remove_if(suggestions_.begin(), suggestions_.end(),
                                      [&](const Suggestion& s) {
                                          return !doc_.findPrimitive(s.constraint.p1) ||
                                                 (s.constraint.p2 && !doc_.findPrimitive(s.constraint.p2)) ||
                                                 (s.constraint.p3 && !doc_.findPrimitive(s.constraint.p3));
                                      }),
                       suggestions_.end());
    if (suggestions_.size() != sBefore) changes_ |= kChangeSuggestions;
}

int InkController::cleanUp() {
    cancel();
    std::set<StrokeId> targets;
    if (!selection_.empty()) {
        targets.insert(selection_.begin(), selection_.end());
    } else {
        for (const auto& s : doc_.strokes())
            if (!doc_.isConverted(s.id)) targets.insert(s.id);
    }
    if (targets.empty()) return 0;

    const std::vector<Primitive> beforeG = doc_.geometry();
    const std::vector<Constraint> beforeC = doc_.constraints();

    // Drop the old geometry of the target strokes, and constraints on it.
    std::vector<Primitive> geom;
    std::set<PrimitiveId> dropped;
    for (const auto& p : beforeG) {
        bool target = targets.count(p.source) != 0;
        for (StrokeId s : p.alsoFrom) target = target || targets.count(s) != 0;
        if (target) dropped.insert(p.id);
        else geom.push_back(p);
    }
    std::vector<Constraint> cons;
    for (const auto& c : beforeC)
        if (!dropped.count(c.p1) && !(c.p2 && dropped.count(c.p2))) cons.push_back(c);

    std::vector<PrimitiveId> fresh;
    for (const auto& s : doc_.strokes()) {  // document order
        if (!targets.count(s.id)) continue;
        StrokeFit f = fitStroke(s, fit);
        const std::size_t first = geom.size();
        for (auto& p : f.primitives) {
            p.id = doc_.newPrimitiveId();
            p.source = s.id;
            fresh.push_back(p.id);
            geom.push_back(p);
        }
        // Joins inside one stroke are certain: record them now.
        const std::size_t n = geom.size() - first;
        auto joinEnd = [&](std::size_t i, std::size_t j) {
            Constraint c;
            c.id = doc_.newConstraintId();
            c.type = ConstraintType::Coincident;
            c.p1 = geom[i].id; c.r1 = PointRef::End;
            c.p2 = geom[j].id; c.r2 = PointRef::Start;
            cons.push_back(c);
        };
        for (std::size_t k = 1; k < n; ++k) joinEnd(first + k - 1, first + k);
        if (f.closed && n >= 2) joinEnd(first + n - 1, first);
    }
    if (fresh.empty() && dropped.empty()) return 0;

    // Join across strokes: ends that meet, cross or nearly meet become one
    // corner, so a shape drawn in several strokes, or left open, closes.
    JoinOptions jo = join;
    jo.jitterMm = fit.jitterMm;
    joinEnds(geom, cons, std::set<PrimitiveId>(fresh.begin(), fresh.end()), jo);
    for (auto& c : cons)
        if (c.id == 0) c.id = doc_.newConstraintId();

    undo_.execute(std::make_unique<GeometryCommand>("Clean up", beforeG, beforeC, geom, cons), doc_);
    changes_ |= kChangeDocument;

    suggestions_.clear();
    for (const auto& c : inferConstraints(doc_.geometry(), doc_.constraints(), fresh, infer))
        suggestions_.push_back({c, true});
    changes_ |= kChangeSuggestions;
    clearSelection();
    return static_cast<int>(fresh.size());
}

std::vector<Vec2> InkController::suggestionLabels() const {
    std::vector<Vec2> out;
    out.reserve(suggestions_.size());
    const double step = labelRadiusMm * 2.2;
    auto clashes = [&](Vec2 p) {
        for (Vec2 q : out)
            if (distance(p, q) < step * 0.95) return true;
        return false;
    };
    for (const auto& s : suggestions_) {
        const Vec2 anchor = constraintAnchor(doc_.geometry(), s.constraint);
        // Just above the constraint if that's free; otherwise the nearest free
        // spot on rings around it, so a crowded label stays close to what it
        // is about (a leader line joins them).
        Vec2 p = anchor + Vec2{0, -step * 0.8};
        if (clashes(p)) {
            bool found = false;
            for (int ring = 1; ring <= 12 && !found; ++ring) {
                const int n = 8 * ring;
                for (int k = 0; k < n && !found; ++k) {
                    const double a = -kPi / 2 + 2 * kPi * k / n;  // starting straight up
                    const Vec2 c = anchor + Vec2{std::cos(a), std::sin(a)} * (step * (0.8 + 0.9 * ring));
                    if (!clashes(c)) {
                        p = c;
                        found = true;
                    }
                }
            }
            for (int guard = 0; !found && guard < 200 && clashes(p); ++guard) p.x += step;  // very crowded
        }
        out.push_back(p);
    }
    return out;
}

std::optional<std::size_t> InkController::suggestionAt(Vec2 p) const {
    if (suggestions_.empty()) return std::nullopt;
    const auto labels = suggestionLabels();
    std::size_t best = labels.size();
    double bestD = tapRadiusMm > 0 ? tapRadiusMm : labelRadiusMm * 1.3;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const double d = distance(p, labels[i]);
        if (d <= bestD) { bestD = d; best = i; }
    }
    if (best == labels.size()) return std::nullopt;
    return best;
}

bool InkController::toggleSuggestionAt(Vec2 p) {
    if (toggleSuggestion3DAt(p)) return true;
    const auto hit = suggestionAt(p);
    if (!hit) return false;
    const std::size_t best = *hit;
    suggestions_[best].accepted = !suggestions_[best].accepted;
    changes_ |= kChangeSuggestions;
    return true;
}

void InkController::setAllSuggestions(bool accepted) {
    for (auto& s : suggestions_) s.accepted = accepted;
    if (!suggestions_.empty()) changes_ |= kChangeSuggestions;
}

int InkController::acceptSuggestions() {
    cancel();
    const int solids = suggestions3d_.empty() ? 0 : accept3D();
    std::vector<Constraint> cons = doc_.constraints();
    int added = 0;
    for (const auto& s : suggestions_) {
        if (!s.accepted) continue;
        Constraint c = s.constraint;
        c.id = doc_.newConstraintId();
        cons.push_back(c);
        ++added;
    }
    suggestions_.clear();
    changes_ |= kChangeSuggestions;
    if (added == 0) return solids;
    std::vector<Primitive> geom = doc_.geometry();
    lastSolve_ = solveConstraints(geom, cons);
    undo_.execute(std::make_unique<GeometryCommand>("Accept constraints", doc_.geometry(),
                                                    doc_.constraints(), geom, cons),
                  doc_);
    changes_ |= kChangeDocument;
    return added;
}

int InkController::cleanUp3D() {
    cancel();
    std::vector<Stroke> use;
    for (const auto& s : doc_.strokes()) {
        const bool chosen = selection_.empty() ? s.solid == 0 : isSelected(s.id);
        if (chosen) use.push_back(s);
    }
    suggestions3d_.clear();
    Interpret3DOptions o = interpret3d;
    o.fit = fit;
    for (auto& b : interpret3D(use, o, false, &note3d)) {
        Suggestion3D sg;
        sg.cabinet = cabinetVersion(use, b, o);
        sg.body = std::move(b);
        suggestions3d_.push_back(std::move(sg));
    }
    changes_ |= kChangeSuggestions;
    return static_cast<int>(suggestions3d_.size());
}

bool InkController::toggleSuggestion3DAt(Vec2 p) {
    const double r = tapRadiusMm > 0 ? tapRadiusMm : labelRadiusMm * 1.3;
    for (auto& s : suggestions3d_) {
        if (distance(p, s.body.labelAt) > r) continue;
        // On -> (cabinet depth, if oblique) -> off -> on.
        s.state = s.state == 0 ? (s.cabinet ? 1 : 2) : s.state == 1 ? 2 : 0;
        changes_ |= kChangeSuggestions;
        return true;
    }
    return false;
}

int InkController::accept3D() {
    std::vector<Solid> after = doc_.solids();
    std::vector<std::pair<StrokeId, SolidId>> marks;
    int added = 0;
    for (const auto& s : suggestions3d_) {
        if (s.state == 2) continue;
        Solid solid = s.shown().solid;
        solid.id = doc_.newSolidId();
        after.push_back(solid);
        for (StrokeId id : s.shown().strokes) marks.push_back({id, solid.id});
        ++added;
    }
    suggestions3d_.clear();
    changes_ |= kChangeSuggestions;
    if (added == 0) return 0;
    std::vector<std::unique_ptr<Command>> parts;
    parts.push_back(std::make_unique<SolidsCommand>("3D clean up", doc_.solids(), after));
    parts.push_back(std::make_unique<MarkStrokesCommand>(marks));
    undo_.execute(std::make_unique<CompositeCommand>("3D clean up", std::move(parts)), doc_);
    changes_ |= kChangeDocument;
    accepted3d_ = true;
    return added;
}

int InkController::suggestFor(const std::vector<PrimitiveId>& focus) {
    suggestions_.clear();
    changes_ |= kChangeSuggestions;
    if (focus.empty()) return 0;
    for (const auto& c : inferConstraints(doc_.geometry(), doc_.constraints(), focus, infer)) {
        if (c.type == ConstraintType::Coincident) continue;  // joins come from snapping and clean up
        suggestions_.push_back({c, true});
    }
    return static_cast<int>(suggestions_.size());
}

int InkController::suggestNow() {
    cancel();
    std::vector<PrimitiveId> focus = selectedPieces_;
    if (selectedPrimitive_) focus.push_back(selectedPrimitive_);
    if (focus.empty()) focus = lastChanged_;
    if (focus.empty())
        for (const auto& p : doc_.geometry()) focus.push_back(p.id);
    return suggestFor(focus);
}

int InkController::inkToSplines() {
    cancel();
    pendingSplines_.clear();
    std::vector<const Stroke*> use;
    for (const auto& s : doc_.strokes()) {
        if (s.points.size() < 2 || s.solid) continue;
        const bool chosen = selection_.empty() ? !doc_.isConverted(s.id) : isSelected(s.id);
        if (chosen) use.push_back(&s);
    }
    // Chains of strokes that meet end to end (each end used once).
    const std::size_t n = use.size();
    std::vector<bool> taken(n, false);
    auto endOf = [&](std::size_t i, int e) { return e == 0 ? use[i]->points.front().pos : use[i]->points.back().pos; };
    for (std::size_t start = 0; start < n; ++start) {
        if (taken[start]) continue;
        taken[start] = true;
        // Grow the chain from both ends.
        std::vector<std::pair<std::size_t, bool>> chain{{start, false}};  // (stroke, reversed)
        for (int side = 0; side < 2; ++side) {
            for (bool grew = true; grew;) {
                grew = false;
                const auto& endLink = side == 0 ? chain.back() : chain.front();
                const Vec2 tip = side == 0 ? endOf(endLink.first, endLink.second ? 0 : 1) : endOf(endLink.first, endLink.second ? 1 : 0);
                for (std::size_t j = 0; j < n && !grew; ++j) {
                    if (taken[j]) continue;
                    for (int e = 0; e < 2 && !grew; ++e) {
                        if (distance(endOf(j, e), tip) > splineJoinMm) continue;
                        taken[j] = true;
                        grew = true;
                        // Joined at its end e: appended it runs from e onwards, prepended it ends at e.
                        if (side == 0) chain.push_back({j, e == 1});
                        else chain.insert(chain.begin(), {j, e == 0});
                    }
                }
            }
        }
        std::vector<Vec2> pts;
        Primitive sp;
        bool construction = true;
        for (const auto& [i, rev] : chain) {
            std::vector<Vec2> q;
            for (const auto& p : use[i]->points) q.push_back(p.pos);
            if (rev) std::reverse(q.begin(), q.end());
            if (!pts.empty() && !q.empty()) q.erase(q.begin());
            pts.insert(pts.end(), q.begin(), q.end());
            construction = construction && use[i]->construction;
        }
        // Thin the points out to about every 0.5 mm.
        std::vector<Vec2> thin;
        for (Vec2 q : pts)
            if (thin.empty() || distance(thin.back(), q) >= 0.5) thin.push_back(q);
        if (distance(thin.back(), pts.back()) > 1e-9) thin.push_back(pts.back());
        double len = 0;
        for (std::size_t i = 1; i < thin.size(); ++i) len += distance(thin[i - 1], thin[i]);
        if (thin.size() < 6 || len < 3.0) continue;
        SplineFitOptions so = inkSplineOptions(len, fit.jitterMm);
        so.closed = distance(thin.front(), thin.back()) < std::max(2.0, 0.06 * len);
        if (so.closed) {
            thin.pop_back();
        } else {
            so.start = thin.front();
            so.end = thin.back();
        }
        const SplineFit f = fitInkSpline(thin, so);
        if (f.ctrl.size() < 4) continue;
        sp = Primitive::spline(f.ctrl, so.closed);
        sp.source = use[chain.front().first]->id;
        for (std::size_t k = 1; k < chain.size(); ++k) sp.alsoFrom.push_back(use[chain[k].first]->id);
        sp.construction = construction;
        pendingSplines_.push_back(std::move(sp));
    }
    changes_ |= kChangeSuggestions;
    return static_cast<int>(pendingSplines_.size());
}

int InkController::acceptPendingSplines() {
    if (pendingSplines_.empty()) return 0;
    std::vector<Primitive> g;
    std::vector<Constraint> c = doc_.constraints();
    // The strokes' old geometry goes (as Clean up replaces it).
    std::vector<StrokeId> strokes;
    for (const auto& s : pendingSplines_) {
        strokes.push_back(s.source);
        strokes.insert(strokes.end(), s.alsoFrom.begin(), s.alsoFrom.end());
    }
    std::vector<PrimitiveId> gone;
    for (const auto& p : doc_.geometry()) {
        bool old = false;
        for (StrokeId s : strokes) old = old || p.from(s);
        if (old) gone.push_back(p.id);
        else g.push_back(p);
    }
    c.erase(std::remove_if(c.begin(), c.end(),
                           [&](const Constraint& k) {
                               for (PrimitiveId id : gone)
                                   if (k.involves(id)) return true;
                               return false;
                           }),
            c.end());
    for (auto s : pendingSplines_) {
        s.id = doc_.newPrimitiveId();
        g.push_back(std::move(s));
    }
    const int n = static_cast<int>(pendingSplines_.size());
    pendingSplines_.clear();
    changes_ |= kChangeSuggestions;
    commitGeometry("Ink to spline", std::move(g), std::move(c));
    return n;
}

void InkController::dismissSuggestions() {
    if (!pendingSplines_.empty()) {
        pendingSplines_.clear();
        changes_ |= kChangeSuggestions;
    }
    if (!suggestions3d_.empty()) {
        suggestions3d_.clear();
        changes_ |= kChangeSuggestions;
    }
    if (suggestions_.empty()) return;
    suggestions_.clear();
    changes_ |= kChangeSuggestions;
}

const InkController::Preview& InkController::preview() const {
    std::vector<std::pair<Constraint, bool>> key;
    key.reserve(suggestions_.size());
    for (const auto& s : suggestions_) key.emplace_back(s.constraint, s.accepted);
    if (previewRevision_ == doc_.revision() && key == previewFor_) return preview_;
    previewRevision_ = doc_.revision();
    previewFor_ = std::move(key);
    preview_ = Preview{};

    // The same solve acceptSuggestions() does, on a copy.
    std::vector<Constraint> cons = doc_.constraints();
    std::set<PrimitiveId> touched;
    for (const auto& s : suggestions_) {
        if (!s.accepted) continue;
        cons.push_back(s.constraint);
        touched.insert(s.constraint.p1);
        if (s.constraint.p2) touched.insert(s.constraint.p2);
        if (s.constraint.p3) touched.insert(s.constraint.p3);
    }
    if (touched.empty()) return preview_;
    std::vector<Primitive> geom = doc_.geometry();
    preview_.solve = solveConstraints(geom, cons);
    // The primitives the new constraints name, and any others the solve moved
    // (joined to them by existing constraints).
    const auto& before = doc_.geometry();
    for (std::size_t i = 0; i < geom.size(); ++i) {
        const Primitive& p = geom[i];
        const Primitive& q = before[i];
        const bool moved = distance(p.a, q.a) > 1e-6 || distance(p.b, q.b) > 1e-6 ||
                           distance(p.centre, q.centre) > 1e-6 || std::fabs(p.radius - q.radius) > 1e-6;
        if (touched.count(p.id) || moved) preview_.geometry.push_back(p);
    }
    return preview_;
}

}  // namespace pensketch
