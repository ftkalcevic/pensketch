// InkController: text (the Text tool, typed and written text, labels).
#include <algorithm>
#include <memory>

#include "pensketch/hit_test.h"
#include "pensketch/ink_controller.h"

namespace pensketch {

Vec2 InkController::textAnchor(const TextItem& t) const { return textAnchorIn(t, doc_.geometry()); }

Rect InkController::textBox(const TextItem& t) const {
    TextItem moved = t;
    moved.anchor = textAnchor(t);
    return textBounds(moved);
}

std::optional<TextId> InkController::hitTextAt(Vec2 p) const {
    std::optional<TextId> best;
    double bestD = 1e300;
    for (const auto& t : doc_.texts()) {
        const Rect b = textBox(t).inflated(std::max(0.5, handleRadiusMm * 0.5));
        if (!b.contains(p)) continue;
        const double d = distance(p, Vec2{0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY)});
        if (d < bestD) {
            bestD = d;
            best = t.id;
        }
    }
    return best;
}

std::optional<TextAttachment> InkController::attachFor(Vec2 anchor, const Rect& box) const {
    // The nearest end, middle or centre of a piece near the text: it becomes a label for that piece.
    const Vec2 c{0.5 * (box.minX + box.maxX), 0.5 * (box.minY + box.maxY)};
    std::optional<TextAttachment> best;
    double bestD = labelAttachMm;
    for (const auto& p : doc_.geometry()) {
        for (PointRef r : {PointRef::Start, PointRef::End, PointRef::Centre}) {
            if (!p.hasEnds() && r != PointRef::Centre) continue;
            const Vec2 q = pointOf(p, r);
            const double d = distance(q, c);
            if (d < bestD) {
                bestD = d;
                best = TextAttachment{p.id, r, anchor - q};
            }
        }
    }
    return best;
}

bool InkController::tick(double nowMs) {
    if (writing_.empty() || recognized_ || mode_ != Mode::Idle) return false;
    if (nowMs - lastWriteMs_ < textPauseMs) return false;
    recognizeWriting();
    return true;
}

void InkController::recognizeWriting() {
    if (writing_.empty()) return;
    candidates_.clear();
    if (recognizer) {
        for (auto& c : recognizer->recognize(writing_, TextHint::Any)) {
            if (c.empty() || std::find(candidates_.begin(), candidates_.end(), c) != candidates_.end()) continue;
            candidates_.push_back(c);
            if (candidates_.size() >= 5) break;
        }
    }
    recognized_ = true;
    changes_ |= kChangeText;
}

bool InkController::acceptWriting(std::size_t index) {
    if (writing_.empty() || index >= candidates_.size()) return false;
    const Rect b = inkBounds(writing_);
    TextItem t;
    t.text = candidates_[index];
    t.anchor = {b.minX, b.minY};
    t.heightMm = std::clamp(b.height() * 0.85, 1.0, 100.0);  // about the size it was written
    t.font = textStyle.font;
    t.bold = textStyle.bold;
    t.italic = textStyle.italic;
    t.ink = writing_;
    if (auto at = attachFor(t.anchor, textBounds(t))) t.attachedTo = at;
    std::vector<TextItem> after = doc_.texts();
    t.id = doc_.newTextId();
    after.push_back(t);
    std::vector<std::unique_ptr<Command>> parts;
    // Ink lassoed from the sketch leaves it (it lives on in the text item).
    std::vector<Document::Removed> removed;
    for (StrokeId id : writingFrom_)
        if (auto r = doc_.remove(id)) removed.push_back(std::move(*r));
    if (!removed.empty()) parts.push_back(std::make_unique<EraseStrokesCommand>(std::move(removed)));
    auto tc = std::make_unique<TextCommand>("Text", doc_.texts(), after);
    tc->apply(doc_);
    parts.push_back(std::move(tc));
    undo_.pushApplied(std::make_unique<CompositeCommand>("Text", std::move(parts)));
    writing_.clear();
    writingFrom_.clear();
    candidates_.clear();
    recognized_ = false;
    changes_ |= kChangeText | kChangeDocument;
    dropStaleState();
    return true;
}

void InkController::writingToInk() {
    if (writing_.empty()) return;
    if (writingFrom_.empty()) {
        // Written in the Text tool: add it to the sketch as ordinary strokes, one undo step.
        std::vector<std::unique_ptr<Command>> parts;
        for (auto& s : writing_) {
            auto add = std::make_unique<AddStrokeCommand>(std::move(s));
            add->apply(doc_);
            parts.push_back(std::move(add));
        }
        undo_.pushApplied(std::make_unique<CompositeCommand>("Draw", std::move(parts)));
        changes_ |= kChangeDocument;
    }
    writing_.clear();
    writingFrom_.clear();
    candidates_.clear();
    recognized_ = false;
    changes_ |= kChangeText;
}

void InkController::cancelWriting() {
    writing_.clear();
    writingFrom_.clear();
    candidates_.clear();
    recognized_ = false;
    changes_ |= kChangeText;
}

bool InkController::lassoToText() {
    cancel();
    std::vector<Stroke> pick;
    std::vector<StrokeId> ids;
    for (const auto& s : doc_.strokes())
        if (isSelected(s.id) && !doc_.isConverted(s.id)) {
            pick.push_back(s);
            ids.push_back(s.id);
        }
    if (pick.empty()) return false;
    writing_ = std::move(pick);
    writingFrom_ = std::move(ids);
    recognizeWriting();
    clearSelection();
    return true;
}

std::optional<InkController::TextEditRequest> InkController::takeTextEditRequest() {
    auto r = editRequest_;
    editRequest_.reset();
    return r;
}

TextId InkController::addText(Vec2 anchor, const std::string& text) {
    if (text.empty()) return 0;
    TextItem t;
    t.text = text;
    t.anchor = anchor;
    t.heightMm = textStyle.heightMm;
    t.font = textStyle.font;
    t.bold = textStyle.bold;
    t.italic = textStyle.italic;
    if (auto at = attachFor(anchor, textBounds(t))) t.attachedTo = at;
    t.id = doc_.newTextId();
    std::vector<TextItem> after = doc_.texts();
    after.push_back(t);
    undo_.execute(std::make_unique<TextCommand>("Text", doc_.texts(), std::move(after)), doc_);
    changes_ |= kChangeDocument;
    return t.id;
}

bool InkController::setTextString(TextId id, const std::string& text) {
    if (text.empty()) return deleteText(id);
    std::vector<TextItem> after = doc_.texts();
    bool found = false;
    for (auto& t : after)
        if (t.id == id && t.text != text) {
            t.text = text;
            found = true;
        }
    if (!found) return false;
    undo_.execute(std::make_unique<TextCommand>("Edit text", doc_.texts(), std::move(after)), doc_);
    changes_ |= kChangeDocument;
    return true;
}

bool InkController::deleteText(TextId id) {
    std::vector<TextItem> after = doc_.texts();
    const auto it = std::find_if(after.begin(), after.end(), [&](const TextItem& t) { return t.id == id; });
    if (it == after.end()) return false;
    after.erase(it);
    undo_.execute(std::make_unique<TextCommand>("Delete text", doc_.texts(), std::move(after)), doc_);
    if (selectedText_ == id) selectedText_ = 0;
    changes_ |= kChangeDocument | kChangeSelection;
    return true;
}

std::vector<TextId> InkController::selectedTexts() const {
    std::vector<TextId> out;
    for (TextId id : lassoTexts_)
        if (doc_.findText(id)) out.push_back(id);
    if (selectedText_ && doc_.findText(selectedText_) &&
        std::find(out.begin(), out.end(), selectedText_) == out.end())
        out.push_back(selectedText_);
    return out;
}

bool InkController::applyTextStyle(const TextStyleChange& c) {
    const std::vector<TextId> ids = selectedTexts();
    if (ids.empty()) {
        // Nothing selected: the style for new text.
        TextItem probe;
        probe.font = textStyle.font;
        probe.heightMm = textStyle.heightMm;
        probe.bold = textStyle.bold;
        probe.italic = textStyle.italic;
        applyStyle(probe, c);
        textStyle = {probe.font, probe.heightMm, probe.bold, probe.italic};
        changes_ |= kChangeText;
        return false;
    }
    std::vector<TextItem> after = doc_.texts();
    bool changed = false;
    for (auto& t : after)
        if (std::find(ids.begin(), ids.end(), t.id) != ids.end()) changed = applyStyle(t, c) || changed;
    if (!changed) return false;
    undo_.execute(std::make_unique<TextCommand>("Text style", doc_.texts(), std::move(after)), doc_);
    changes_ |= kChangeDocument;
    return true;
}

TextStyle InkController::currentTextStyle() const {
    const auto ids = selectedTexts();
    if (!ids.empty())
        if (const TextItem* t = doc_.findText(ids.front()))
            return {t->font.empty() ? std::string(kDefaultTextFont) : t->font, t->heightMm, t->bold, t->italic};
    return textStyle;
}

bool InkController::setTextStyle(TextId id, const TextStyleChange& c) {
    std::vector<TextItem> after = doc_.texts();
    bool changed = false;
    for (auto& t : after)
        if (t.id == id) changed = applyStyle(t, c);
    if (!changed) return false;
    undo_.execute(std::make_unique<TextCommand>("Text style", doc_.texts(), std::move(after)), doc_);
    changes_ |= kChangeDocument;
    return true;
}

bool InkController::textToInk(TextId id) {
    const TextItem* t = doc_.findText(id);
    if (!t || t->ink.empty()) return false;
    std::vector<std::unique_ptr<Command>> parts;
    for (Stroke s : t->ink) {
        s.id = 0;  // fresh ids: the old ones may have been reused
        auto add = std::make_unique<AddStrokeCommand>(std::move(s));
        add->apply(doc_);
        parts.push_back(std::move(add));
    }
    std::vector<TextItem> after = doc_.texts();
    after.erase(std::find_if(after.begin(), after.end(), [&](const TextItem& x) { return x.id == id; }));
    auto tc = std::make_unique<TextCommand>("Back to ink", doc_.texts(), after);
    tc->apply(doc_);
    parts.push_back(std::move(tc));
    undo_.pushApplied(std::make_unique<CompositeCommand>("Back to ink", std::move(parts)));
    if (selectedText_ == id) selectedText_ = 0;
    changes_ |= kChangeDocument | kChangeSelection;
    return true;
}

void InkController::selectText(TextId id) {
    selectedText_ = doc_.findText(id) ? id : 0;
    if (selectedText_) {
        selectedPrimitive_ = 0;
        selection_.clear();
    }
    changes_ |= kChangeSelection;
}

}  // namespace pensketch
