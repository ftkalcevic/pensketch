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
    Removed r{*i, std::move(strokes_[*i])};
    strokes_.erase(strokes_.begin() + static_cast<std::ptrdiff_t>(*i));
    ++revision_;
    return r;
}

std::vector<Stroke> Document::takeAll() {
    std::vector<Stroke> out;
    out.swap(strokes_);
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
    return r;
}

}  // namespace pensketch
