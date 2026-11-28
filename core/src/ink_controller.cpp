#include "pensketch/ink_controller.h"

#include <memory>

#include "pensketch/hit_test.h"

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
    changes_ |= kChangePenState;
    if (e.eraser || mode_ == Mode::Erasing) changes_ |= kChangeEraser;
}

std::optional<Vec2> InkController::eraserCursor() const {
    if (mode_ == Mode::Erasing) return lastErasePos_;
    if (state_.inRange && state_.eraser) return state_.pos;
    return std::nullopt;
}

void InkController::handle(const PenEvent& e) {
    // Palm rejection: fingers never interrupt the pen, and are ignored
    // entirely unless touch drawing is switched on.
    if (e.kind == PointerKind::Touch) {
        if (!touchDraws || penInRange_) return;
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
            if (state_.eraser) changes_ |= kChangeEraser;
            state_.inRange = false;
            state_.inContact = false;
            changes_ |= kChangePenState;
            break;

        case PenAction::Down:
            if (e.kind == PointerKind::Pen) penInRange_ = true;
            if (mode_ != Mode::Idle) finish();
            updateState(e, true);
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
    if (e.eraser) {
        mode_ = Mode::Erasing;
        erased_.clear();
        lastErasePos_ = e.pos;
        eraseAlong(e.pos, e.pos);
        changes_ |= kChangeEraser;
    } else {
        mode_ = Mode::Drawing;
        active_ = Stroke{};
        active_.style = style;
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
    }
}

void InkController::eraseAlong(Vec2 a, Vec2 b) {
    for (StrokeId id : strokesHitByEraser(doc_, a, b, eraserRadiusMm, curve)) {
        if (auto removed = doc_.remove(id)) {
            erased_.push_back(std::move(*removed));
            changes_ |= kChangeDocument;
        }
    }
    lastErasePos_ = b;
}

void InkController::finish() {
    if (mode_ == Mode::Drawing) {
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
    }
    mode_ = Mode::Idle;
}

void InkController::abort() {
    if (mode_ == Mode::Drawing) {
        active_ = Stroke{};
        changes_ |= kChangeActiveStroke;
    } else if (mode_ == Mode::Erasing) {
        // The platform withdrew the contact: put erased strokes back.
        for (auto it = erased_.rbegin(); it != erased_.rend(); ++it)
            doc_.insertAt(it->index, it->stroke);
        if (!erased_.empty()) changes_ |= kChangeDocument;
        erased_.clear();
        changes_ |= kChangeEraser;
    }
    mode_ = Mode::Idle;
}

void InkController::cancel() {
    if (mode_ == Mode::Drawing) {
        abort();
    } else if (mode_ == Mode::Erasing) {
        finish();  // keep what was erased, as one undo step
    }
}

bool InkController::undo() {
    cancel();
    const bool ok = undo_.undo(doc_);
    if (ok) changes_ |= kChangeDocument;
    return ok;
}

bool InkController::redo() {
    cancel();
    const bool ok = undo_.redo(doc_);
    if (ok) changes_ |= kChangeDocument;
    return ok;
}

void InkController::clear() {
    cancel();
    if (doc_.empty()) return;
    undo_.execute(std::make_unique<ClearCommand>(), doc_);
    changes_ |= kChangeDocument;
}

}  // namespace pensketch
