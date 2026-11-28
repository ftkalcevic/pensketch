#include "pensketch/ink_controller.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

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
    if (e.eraser || mode_ == Mode::Erasing || tool_ == Tool::Erase) changes_ |= kChangeEraser;
}

std::optional<Vec2> InkController::eraserCursor() const {
    if (mode_ == Mode::Erasing) return lastErasePos_;
    if (state_.inRange && (state_.eraser || (tool_ == Tool::Erase && state_.kind != PointerKind::Touch)))
        return state_.pos;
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
    if (e.eraser || tool_ == Tool::Erase) {
        mode_ = Mode::Erasing;
        erased_.clear();
        lastErasePos_ = e.pos;
        eraseAlong(e.pos, e.pos);
        changes_ |= kChangeEraser;
    } else if (tool_ == Tool::Select) {
        mode_ = Mode::Lassoing;
        lasso_.assign(1, e.pos);
        changes_ |= kChangeSelection;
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
    } else if (mode_ == Mode::Lassoing) {
        if (lasso_.empty() || lasso_.back() != e.pos) lasso_.push_back(e.pos);
        changes_ |= kChangeSelection;
    }
}

void InkController::eraseAlong(Vec2 a, Vec2 b) {
    std::vector<StrokeId> ids = strokesHitByEraser(doc_, a, b, eraserRadiusMm, curve);
    // Touching fitted geometry erases the stroke it came from.
    for (const auto& p : doc_.geometry())
        if (eraserHitsPrimitive(p, a, b, eraserRadiusMm) &&
            std::find(ids.begin(), ids.end(), p.source) == ids.end())
            ids.push_back(p.source);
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
    if (mode_ == Mode::Drawing) {
        const bool tap = !active_.points.empty() &&
                         distance(active_.points.front().pos, active_.points.back().pos) <= tapMaxMm &&
                         active_.bounds().width() <= tapMaxMm && active_.bounds().height() <= tapMaxMm;
        if (tap && !suggestions_.empty() && toggleSuggestionAt(active_.points.front().pos)) {
            active_.points.clear();  // the tap was for a label, not ink
        }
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
    }
    mode_ = Mode::Idle;
}

void InkController::finishLasso() {
    Rect box;
    for (Vec2 v : lasso_) box.add(v);
    const bool tap = box.width() <= tapMaxMm && box.height() <= tapMaxMm;
    if (tap) {
        const Vec2 p = lasso_.front();
        if (!(suggestions_.size() && toggleSuggestionAt(p))) {
            // Tap a stroke to add it to (or remove it from) the selection.
            const StrokeId id = nearestStroke(doc_, p, labelRadiusMm, curve);
            if (id) {
                auto it = std::find(selection_.begin(), selection_.end(), id);
                if (it == selection_.end()) selection_.push_back(id);
                else selection_.erase(it);
            } else {
                selection_.clear();
            }
        }
    } else {
        selection_ = strokesInLasso(doc_, lasso_);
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
    }
    mode_ = Mode::Idle;
}

void InkController::cancel() {
    if (mode_ == Mode::Drawing || mode_ == Mode::Lassoing) {
        abort();
    } else if (mode_ == Mode::Erasing) {
        finish();  // keep what was erased, as one undo step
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
    if (t == tool_) return;
    cancel();
    tool_ = t;
    changes_ |= kChangeSelection;
}

bool InkController::isSelected(StrokeId id) const {
    return std::find(selection_.begin(), selection_.end(), id) != selection_.end();
}

void InkController::clearSelection() {
    if (selection_.empty()) return;
    selection_.clear();
    changes_ |= kChangeSelection;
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
    const std::size_t sBefore = suggestions_.size();
    suggestions_.erase(std::remove_if(suggestions_.begin(), suggestions_.end(),
                                      [&](const Suggestion& s) {
                                          return !doc_.findPrimitive(s.constraint.p1) ||
                                                 (s.constraint.p2 && !doc_.findPrimitive(s.constraint.p2));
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
        if (targets.count(p.source)) dropped.insert(p.id);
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

bool InkController::toggleSuggestionAt(Vec2 p) {
    const auto labels = suggestionLabels();
    std::size_t best = labels.size();
    double bestD = tapRadiusMm > 0 ? tapRadiusMm : labelRadiusMm * 1.3;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const double d = distance(p, labels[i]);
        if (d <= bestD) { bestD = d; best = i; }
    }
    if (best == labels.size()) return false;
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
    if (added == 0) return 0;
    std::vector<Primitive> geom = doc_.geometry();
    lastSolve_ = solveConstraints(geom, cons);
    undo_.execute(std::make_unique<GeometryCommand>("Accept constraints", doc_.geometry(),
                                                    doc_.constraints(), geom, cons),
                  doc_);
    changes_ |= kChangeDocument;
    return added;
}

void InkController::dismissSuggestions() {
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
