#include "pensketch/design_history.h"

namespace pensketch {

DesignSnapshot snapshotOf(const Design& d) { return {d.features(), d.designContent().solids()}; }

void restore(Design& d, const DesignSnapshot& s) {
    d.setFeatures(s.features);
    if (!(d.designContent().solids() == s.solids)) d.designContent().setSolids(s.solids);
}

void DesignHistory::record(std::string name, DesignSnapshot before, DesignSnapshot after) {
    if (before == after) return;
    if (cleanIndex_ > static_cast<long long>(undo_.size())) cleanIndex_ = -1;  // the clean state was undone and is now gone
    undo_.push_back({std::move(name), std::move(before), std::move(after)});
    redo_.clear();
}

bool DesignHistory::undo(Design& d) {
    if (undo_.empty()) return false;
    Step s = std::move(undo_.back());
    undo_.pop_back();
    restore(d, s.before);
    redo_.push_back(std::move(s));
    return true;
}

bool DesignHistory::redo(Design& d) {
    if (redo_.empty()) return false;
    Step s = std::move(redo_.back());
    redo_.pop_back();
    restore(d, s.after);
    undo_.push_back(std::move(s));
    return true;
}

void DesignHistory::clear() {
    undo_.clear();
    redo_.clear();
    cleanIndex_ = 0;
}

}  // namespace pensketch
