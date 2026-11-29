#include "pensketch/undo.h"

#include <algorithm>

namespace pensketch {

void AddStrokeCommand::apply(Document& doc) {
    if (stroke_.id == 0) {
        stroke_.id = doc.add(stroke_);
    } else {
        doc.add(stroke_);
    }
}

void AddStrokeCommand::revert(Document& doc) { doc.remove(stroke_.id); }

EraseStrokesCommand::EraseStrokesCommand(std::vector<Document::Removed> removed)
    : removed_(std::move(removed)) {}

void EraseStrokesCommand::apply(Document& doc) {
    // Remove in the original order; indexes recorded at removal stay valid
    // because each was captured after the previous removals.
    for (auto& r : removed_) {
        if (auto got = doc.remove(r.stroke.id)) r = std::move(*got);
    }
}

void EraseStrokesCommand::revert(Document& doc) {
    // Put back in reverse removal order so each index is valid again.
    for (auto it = removed_.rbegin(); it != removed_.rend(); ++it) doc.restore(*it);
}

void ClearCommand::apply(Document& doc) {
    savedGeometry_ = doc.geometry();
    savedConstraints_ = doc.constraints();
    savedTexts_ = doc.texts();
    saved_ = doc.takeAll();
}

void ClearCommand::revert(Document& doc) {
    doc.replaceAll(saved_);
    doc.setGeometry(savedGeometry_, savedConstraints_);
    doc.setTexts(savedTexts_);
    saved_.clear();
}

void UndoStack::push(std::unique_ptr<Command> cmd) {
    if (cleanIndex_ > static_cast<long long>(undo_.size())) cleanIndex_ = -1;  // clean state was in redo
    redo_.clear();
    undo_.push_back(std::move(cmd));
    if (undo_.size() > limit_) {
        undo_.erase(undo_.begin());
        if (cleanIndex_ >= 0) --cleanIndex_;  // may become -1: unreachable
    }
}

void UndoStack::execute(std::unique_ptr<Command> cmd, Document& doc) {
    cmd->apply(doc);
    push(std::move(cmd));
}

void UndoStack::pushApplied(std::unique_ptr<Command> cmd) { push(std::move(cmd)); }

bool UndoStack::undo(Document& doc) {
    if (undo_.empty()) return false;
    auto cmd = std::move(undo_.back());
    undo_.pop_back();
    cmd->revert(doc);
    redo_.push_back(std::move(cmd));
    return true;
}

bool UndoStack::redo(Document& doc) {
    if (redo_.empty()) return false;
    auto cmd = std::move(redo_.back());
    redo_.pop_back();
    cmd->apply(doc);
    undo_.push_back(std::move(cmd));
    return true;
}

void UndoStack::clear() {
    undo_.clear();
    redo_.clear();
    cleanIndex_ = 0;
}

}  // namespace pensketch
