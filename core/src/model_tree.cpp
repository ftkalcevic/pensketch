#include "pensketch/model_tree.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace pensketch {

namespace {

const Color kPanel{0.965f, 0.965f, 0.955f, 0.94f};
const Color kBorder{0.80f, 0.80f, 0.78f, 1.f};
const Color kTitle{0.13f, 0.13f, 0.17f, 1.f};
const Color kSection{0.45f, 0.45f, 0.48f, 1.f};
const Color kText{0.15f, 0.15f, 0.20f, 1.f};
const Color kHover{0.88f, 0.90f, 0.94f, 1.f};
const Color kSelected{0.80f, 0.87f, 0.97f, 1.f};
const Color kAccent{0.16f, 0.42f, 0.80f, 1.f};

Rect rect(double x0, double y0, double x1, double y1) {
    Rect r;
    r.add({x0, y0});
    r.add({x1, y1});
    return r;
}

// One character of the icon font, as UTF-8.
std::string glyph(unsigned cp) {
    std::string s;
    s += static_cast<char>(0xE0 | (cp >> 12));
    s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    s += static_cast<char>(0x80 | (cp & 0x3F));
    return s;
}

}  // namespace

std::vector<TreeItem> ModelTree::itemsFor(const Design& design, const std::vector<FeatureResult>* results) {
    std::vector<TreeItem> out;
    out.push_back({TreeItem::Kind::Section, 0, "Origin planes"});
    for (const auto& p : design.planes())
        if (p.isOrigin()) out.push_back({TreeItem::Kind::Plane, p.id, p.name + " plane"});
    out.push_back({TreeItem::Kind::Section, 0, design.sketches().empty() ? "Sketches (none yet)" : "Sketches"});
    for (const auto& s : design.sketches()) {
        const Plane& pl = design.planeOf(s);
        std::string label = s.name;
        if (pl.isOrigin()) label += " (" + pl.name + ")";
        out.push_back({TreeItem::Kind::Sketch, s.id, label});
    }
    if (!design.features().empty()) {
        out.push_back({TreeItem::Kind::Section, 0, "Features"});
        for (const auto& f : design.features()) {
            TreeItem it{TreeItem::Kind::Feature, f.id, f.name};
            char depth[48];
            if (f.depthType == DepthType::ThroughAll) std::snprintf(depth, sizeof depth, " (through)");
            else std::snprintf(depth, sizeof depth, " (%.4g mm%s)", f.depth, f.depthType == DepthType::Symmetric ? " sym" : "");
            it.label += depth;
            if (results)
                for (const auto& r : *results)
                    if (r.id == f.id && !r.ok) it.failed = true;
            if (it.failed) it.label += " - failed";
            out.push_back(it);
        }
    }
    return out;
}

void ModelTree::layout(Vec2 topLeft, double widthPx, double rowPx, double maxBottom) {
    origin_ = topLeft;
    width_ = widthPx;
    row_ = rowPx;
    maxBottom_ = maxBottom;
}

int ModelTree::visibleRows() const {
    if (collapsed_ || row_ <= 0) return 0;
    const int fit = static_cast<int>(std::floor((maxBottom_ - origin_.y) / row_)) - 1;
    return std::clamp(fit, 0, static_cast<int>(items_.size()));
}

Rect ModelTree::bounds() const {
    if (row_ <= 0) return {};
    const double w = collapsed_ ? std::min(width_, row_ * 3.2) : width_;
    return rect(origin_.x, origin_.y, origin_.x + w, origin_.y + row_ * (1 + visibleRows()));
}

Rect ModelTree::rowRect(int index) const {
    if (index == kHeader) return rect(origin_.x, origin_.y, bounds().maxX, origin_.y + row_);
    if (index < 0 || index >= visibleRows()) return {};
    const double y = origin_.y + row_ * (1 + index);
    return rect(origin_.x, y, origin_.x + width_, y + row_);
}

int ModelTree::hitTest(Vec2 p) const {
    if (!contains(p)) return kNone;
    if (rowRect(kHeader).contains(p)) return kHeader;
    const int i = static_cast<int>(std::floor((p.y - origin_.y) / row_)) - 1;
    return i >= 0 && i < visibleRows() ? i : kNone;
}

bool ModelTree::hover(Vec2 p) {
    const int h = hitTest(p);
    if (h == hovered_) return false;
    hovered_ = h;
    return true;
}

bool ModelTree::leave() {
    if (hovered_ == kNone) return false;
    hovered_ = kNone;
    return true;
}

void ModelTree::draw(Canvas& canvas, TreeItem::Kind selectedKind, std::uint64_t selectedId,
                     std::uint64_t editingSketch) const {
    if (row_ <= 0) return;
    const Rect all = bounds();
    canvas.fillRoundedRect(all, row_ * 0.15, kPanel);
    canvas.strokePolyline({{all.minX, all.minY}, {all.maxX, all.minY}, {all.maxX, all.maxY}, {all.minX, all.maxY}},
                          kBorder, 1.0, true);
    const double text = row_ * 0.36, pad = row_ * 0.25;

    // Header: the chevron and the title.
    const Rect head = rowRect(kHeader);
    if (hovered_ == kHeader) canvas.fillRect(head, kHover);
    canvas.drawText(rect(head.minX, head.minY, head.minX + row_, head.maxY), glyph(collapsed_ ? 0xE76C : 0xE70D),
                    row_ * 0.36, kTitle, Canvas::Font::Icons);
    if (!collapsed_)
        canvas.drawTextLeft(rect(head.minX + row_, head.minY + (row_ - text * 1.3) * 0.5, head.maxX, head.maxY), "Model",
                            text, kTitle, {}, true);
    else
        canvas.drawText(rect(head.minX + row_ * 0.8, head.minY, head.maxX, head.maxY), glyph(0xE8FD), row_ * 0.36,
                        kTitle, Canvas::Font::Icons);

    for (int i = 0; i < visibleRows(); ++i) {
        const TreeItem& it = items_[static_cast<std::size_t>(i)];
        const Rect r = rowRect(i);
        const double ty = r.minY + (row_ - text * 1.3) * 0.5;
        if (it.kind == TreeItem::Kind::Section) {
            canvas.drawTextLeft(rect(r.minX + pad, ty + text * 0.15, r.maxX, r.maxY), it.label, text * 0.85, kSection);
            continue;
        }
        const bool selected = it.kind == selectedKind && it.id == selectedId;
        if (selected) canvas.fillRect(r, kSelected);
        else if (hovered_ == i) canvas.fillRect(r, kHover);
        const bool editing = it.kind == TreeItem::Kind::Sketch && it.id == editingSketch;
        if (editing) canvas.fillRect(rect(r.minX, r.minY + 2, r.minX + 4, r.maxY - 2), kAccent);
        const unsigned icon = it.kind == TreeItem::Kind::Plane ? 0xE80A : it.kind == TreeItem::Kind::Sketch ? 0xEE56 : 0xF158;
        canvas.drawText(rect(r.minX + pad * 0.5, r.minY, r.minX + pad * 0.5 + row_ * 0.8, r.maxY), glyph(icon),
                        row_ * 0.34, editing ? kAccent : kText, Canvas::Font::Icons);
        canvas.drawTextLeft(rect(r.minX + pad * 0.5 + row_ * 0.85, ty, r.maxX, r.maxY), it.label, text,
                            it.failed ? Color{0.80f, 0.20f, 0.15f, 1.f} : editing ? kAccent : kText, {}, editing);
    }
}

}  // namespace pensketch
