#include "pensketch/document.h"

#include <algorithm>
#include <stdexcept>

namespace pensketch {

StrokeId Document::add(Stroke stroke) {
    if (stroke.id == 0) stroke.id = nextId_;
    noteId(stroke.id);
    const StrokeId id = stroke.id;
    strokes_.push_back(std::move(stroke));
    ++revision_;
    return id;
}

void Document::insertAt(std::size_t index, Stroke stroke) {
    if (stroke.id == 0) throw std::invalid_argument("Document::insertAt needs a stroke id");
    noteId(stroke.id);
    index = std::min(index, strokes_.size());
    strokes_.insert(strokes_.begin() + static_cast<std::ptrdiff_t>(index), std::move(stroke));
    ++revision_;
}

std::optional<std::size_t> Document::indexOf(StrokeId id) const {
    for (std::size_t i = 0; i < strokes_.size(); ++i)
        if (strokes_[i].id == id) return i;
    return std::nullopt;
}

const Stroke* Document::find(StrokeId id) const {
    const auto i = indexOf(id);
    return i ? &strokes_[*i] : nullptr;
}

std::optional<Document::Removed> Document::remove(StrokeId id) {
    const auto i = indexOf(id);
    if (!i) return std::nullopt;
    Removed r;
    r.index = *i;
    r.stroke = std::move(strokes_[*i]);
    strokes_.erase(strokes_.begin() + static_cast<std::ptrdiff_t>(*i));

    std::vector<PrimitiveId> gone;
    for (std::size_t k = 0; k < geometry_.size(); ++k)
        if (geometry_[k].from(id)) {
            r.primitives.emplace_back(k, geometry_[k]);
            gone.push_back(geometry_[k].id);
        }
    for (std::size_t k = 0; k < constraints_.size(); ++k)
        for (PrimitiveId p : gone)
            if (constraints_[k].involves(p)) {
                r.constraints.emplace_back(k, constraints_[k]);
                break;
            }
    for (auto it = r.primitives.rbegin(); it != r.primitives.rend(); ++it)
        geometry_.erase(geometry_.begin() + static_cast<std::ptrdiff_t>(it->first));
    for (auto it = r.constraints.rbegin(); it != r.constraints.rend(); ++it)
        constraints_.erase(constraints_.begin() + static_cast<std::ptrdiff_t>(it->first));
    ++revision_;
    return r;
}

void Document::restore(const Removed& r) {
    insertAt(r.index, r.stroke);
    for (const auto& [k, p] : r.primitives)
        geometry_.insert(geometry_.begin() + static_cast<std::ptrdiff_t>(std::min(k, geometry_.size())), p);
    for (const auto& [k, c] : r.constraints)
        constraints_.insert(constraints_.begin() + static_cast<std::ptrdiff_t>(std::min(k, constraints_.size())), c);
    ++revision_;
}

std::vector<Stroke> Document::takeAll() {
    std::vector<Stroke> out;
    out.swap(strokes_);
    geometry_.clear();
    constraints_.clear();
    texts_.clear();
    ++revision_;
    return out;
}

void Document::replaceAll(std::vector<Stroke> strokes) {
    strokes_.clear();
    for (auto& s : strokes) noteId(s.id);
    for (auto& s : strokes) {
        if (s.id == 0) s.id = nextId_++;
        strokes_.push_back(std::move(s));
    }
    ++revision_;
}

Rect Document::bounds() const {
    Rect r;
    for (const auto& s : strokes_) r.addRect(s.bounds());
    for (const auto& p : geometry_) r.addRect(pensketch::bounds(p));
    return r;
}

const Primitive* Document::findPrimitive(PrimitiveId id) const {
    for (const auto& p : geometry_)
        if (p.id == id) return &p;
    return nullptr;
}

void Document::setGeometry(std::vector<Primitive> geometry, std::vector<Constraint> constraints) {
    for (const auto& p : geometry)
        if (p.id >= nextPrimitiveId_) nextPrimitiveId_ = p.id + 1;
    for (const auto& c : constraints)
        if (c.id >= nextConstraintId_) nextConstraintId_ = c.id + 1;
    for (auto& p : geometry)
        if (p.id == 0) p.id = nextPrimitiveId_++;
    for (auto& c : constraints)
        if (c.id == 0) c.id = nextConstraintId_++;
    geometry_ = std::move(geometry);
    constraints_ = std::move(constraints);
    ++revision_;
}

const TextItem* Document::findText(TextId id) const {
    for (const auto& t : texts_)
        if (t.id == id) return &t;
    return nullptr;
}

void Document::setTexts(std::vector<TextItem> texts) {
    for (const auto& t : texts)
        if (t.id >= nextTextId_) nextTextId_ = t.id + 1;
    for (auto& t : texts)
        if (t.id == 0) t.id = nextTextId_++;
    texts_ = std::move(texts);
    ++revision_;
}

bool Document::setStrokeSolid(StrokeId id, SolidId solid) {
    for (auto& s : strokes_)
        if (s.id == id) {
            s.solid = solid;
            ++revision_;
            return true;
        }
    return false;
}

void Document::setSolids(std::vector<Solid> solids) {
    for (const auto& s : solids)
        if (s.id >= nextSolidId_) nextSolidId_ = s.id + 1;
    for (auto& s : solids)
        if (s.id == 0) s.id = nextSolidId_++;
    solids_ = std::move(solids);
    ++revision_;
}

bool Document::isConverted(StrokeId id) const {
    for (const auto& p : geometry_)
        if (p.from(id)) return true;
    return false;
}

}  // namespace pensketch
