// A sketch document: an ordered list of strokes (later: fitted geometry,
// constraints, dimensions). Drawing order is list order.
#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "pensketch/stroke.h"

namespace pensketch {

class Document {
public:
    const std::vector<Stroke>& strokes() const { return strokes_; }
    std::size_t size() const { return strokes_.size(); }
    bool empty() const { return strokes_.empty(); }

    // Appends a stroke. Assigns a fresh id if stroke.id is 0. Returns the id.
    StrokeId add(Stroke stroke);

    // Inserts at index (clamped to the end). Keeps the stroke's id, which must
    // be non-zero; used by undo to put strokes back where they were.
    void insertAt(std::size_t index, Stroke stroke);

    // Index of the stroke with this id, if present.
    std::optional<std::size_t> indexOf(StrokeId id) const;
    const Stroke* find(StrokeId id) const;

    // Removes the stroke with this id; returns it with its former index.
    struct Removed {
        std::size_t index;
        Stroke stroke;
    };
    std::optional<Removed> remove(StrokeId id);

    // Removes everything and returns the old strokes.
    std::vector<Stroke> takeAll();

    // Replaces all strokes (e.g. after loading). Ids are kept; zero ids are
    // assigned. The id counter moves past the largest id seen.
    void replaceAll(std::vector<Stroke> strokes);

    Rect bounds() const;

    // Incremented on every change, so views can tell when to redraw caches.
    std::uint64_t revision() const { return revision_; }

private:
    void noteId(StrokeId id) { if (id >= nextId_) nextId_ = id + 1; }

    std::vector<Stroke> strokes_;
    StrokeId nextId_ = 1;
    std::uint64_t revision_ = 0;
};

}  // namespace pensketch
