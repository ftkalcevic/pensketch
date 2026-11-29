// A sketch document: the ink strokes in drawing order, plus the geometry
// fitted from them (lines, arcs, circles) and the accepted constraints.
// The ink is never changed by fitting; geometry records which stroke it came from.
#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/primitive.h"
#include "pensketch/solid.h"
#include "pensketch/stroke.h"
#include "pensketch/text.h"

namespace pensketch {

class Document {
public:
    // ---- Ink ----
    const std::vector<Stroke>& strokes() const { return strokes_; }
    std::size_t size() const { return strokes_.size(); }
    bool empty() const { return strokes_.empty(); }

    // Appends a stroke. Assigns a fresh id if stroke.id is 0. Returns the id.
    StrokeId add(Stroke stroke);

    // Inserts at index (clamped to the end). Keeps the stroke's id, which must
    // be non-zero.
    void insertAt(std::size_t index, Stroke stroke);

    std::optional<std::size_t> indexOf(StrokeId id) const;
    const Stroke* find(StrokeId id) const;

    // Removing a stroke also removes the geometry fitted from it and any
    // constraints on that geometry. Everything needed to put it back is kept.
    struct Removed {
        std::size_t index = 0;
        Stroke stroke;
        std::vector<std::pair<std::size_t, Primitive>> primitives;    // (former index, primitive), ascending
        std::vector<std::pair<std::size_t, Constraint>> constraints;  // (former index, constraint), ascending
    };
    std::optional<Removed> remove(StrokeId id);
    // Undoes a remove (restore in reverse order of removal).
    void restore(const Removed& r);

    // Removes all strokes (and all geometry); returns the old strokes.
    std::vector<Stroke> takeAll();

    // Replaces all strokes (e.g. after loading). Ids are kept; zero ids are
    // assigned. The id counter moves past the largest id seen.
    void replaceAll(std::vector<Stroke> strokes);

    Rect bounds() const;

    // ---- Geometry ----
    const std::vector<Primitive>& geometry() const { return geometry_; }
    const std::vector<Constraint>& constraints() const { return constraints_; }
    const Primitive* findPrimitive(PrimitiveId id) const;

    // Replaces geometry and constraints together. Zero ids are assigned.
    void setGeometry(std::vector<Primitive> geometry, std::vector<Constraint> constraints);
    PrimitiveId newPrimitiveId() { return nextPrimitiveId_++; }
    ConstraintId newConstraintId() { return nextConstraintId_++; }

    // ---- Text ----
    const std::vector<TextItem>& texts() const { return texts_; }
    const TextItem* findText(TextId id) const;
    // Replaces all text items. Zero ids are assigned.
    void setTexts(std::vector<TextItem> texts);
    TextId newTextId() { return nextTextId_++; }

    // ---- 3D ----
    const std::vector<Solid>& solids() const { return solids_; }
    // Replaces all solids. Zero ids are assigned.
    void setSolids(std::vector<Solid> solids);
    // Marks a stroke as read into a solid (0: not). False if there's no such stroke.
    bool setStrokeSolid(StrokeId id, SolidId solid);
    SolidId newSolidId() { return nextSolidId_++; }

    // True when some geometry was fitted from this stroke.
    bool isConverted(StrokeId id) const;

    // Incremented on every change, so views can tell when to redraw caches.
    std::uint64_t revision() const { return revision_; }

private:
    void noteId(StrokeId id) { if (id >= nextId_) nextId_ = id + 1; }

    std::vector<Stroke> strokes_;
    std::vector<Primitive> geometry_;
    std::vector<Constraint> constraints_;
    std::vector<TextItem> texts_;
    std::vector<Solid> solids_;
    TextId nextTextId_ = 1;
    SolidId nextSolidId_ = 1;
    StrokeId nextId_ = 1;
    PrimitiveId nextPrimitiveId_ = 1;
    ConstraintId nextConstraintId_ = 1;
    std::uint64_t revision_ = 0;
};

}  // namespace pensketch
