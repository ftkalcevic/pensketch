// Undo and redo for changes to the design itself (features added, edited or
// deleted; the design's own solids), as snapshots before and after. Sketch
// contents have their own undo (each sketch's UndoStack). Portable.
#pragma once

#include <string>
#include <vector>

#include "pensketch/design.h"

namespace pensketch {

struct DesignSnapshot {
    std::vector<Feature> features;
    std::vector<Solid> solids;  // the design's own
    bool operator==(const DesignSnapshot& o) const { return features == o.features && solids == o.solids; }
};

DesignSnapshot snapshotOf(const Design& d);
void restore(Design& d, const DesignSnapshot& s);

class DesignHistory {
public:
    // Records a change already made (before -> after). Clears redo.
    void record(std::string name, DesignSnapshot before, DesignSnapshot after);
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    std::string undoName() const { return canUndo() ? undo_.back().name : std::string(); }
    bool undo(Design& d);
    bool redo(Design& d);
    void clear();
    bool isClean() const { return cleanIndex_ == static_cast<long long>(undo_.size()); }
    void markClean() { cleanIndex_ = static_cast<long long>(undo_.size()); }

private:
    struct Step {
        std::string name;
        DesignSnapshot before, after;
    };
    std::vector<Step> undo_, redo_;
    long long cleanIndex_ = 0;
};

}  // namespace pensketch
