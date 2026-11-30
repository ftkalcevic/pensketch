// The model tree: a panel listing the origin planes and the sketches, sized
// for a finger (rows a set height in mm on the glass, worked out by the
// platform layer), collapsible to just its header. Platform-free like the
// ribbon: layout, hit testing, hover and drawing through Canvas.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "pensketch/canvas.h"
#include "pensketch/design.h"
#include "pensketch/kernel.h"

namespace pensketch {

struct TreeItem {
    enum class Kind : std::uint8_t { Section, Plane, Sketch, Feature };
    Kind kind = Kind::Section;
    std::uint64_t id = 0;  // plane, sketch or feature id
    std::string label;
    bool failed = false;   // a feature that couldn't be built
};

class ModelTree {
public:
    static constexpr int kNone = -1;
    static constexpr int kHeader = -2;  // the title row: tap to collapse or open

    // The rows for a design: "Origin planes" (XY, XZ, YZ), "Sketches", then
    // "Features" (marked when they failed, from the last rebuild's results).
    static std::vector<TreeItem> itemsFor(const Design& design, const std::vector<FeatureResult>* results = nullptr);

    void setItems(std::vector<TreeItem> items) { items_ = std::move(items); }
    const std::vector<TreeItem>& items() const { return items_; }

    // Lays the panel out from its top-left corner: rowPx tall rows, widthPx
    // wide, cut off at maxBottom.
    void layout(Vec2 topLeft, double widthPx, double rowPx, double maxBottom);

    bool collapsed() const { return collapsed_; }
    void setCollapsed(bool c) { collapsed_ = c; }
    void toggle() { collapsed_ = !collapsed_; }

    Rect bounds() const;
    bool contains(Vec2 p) const { return bounds().contains(p); }
    // kHeader, an index into items() (sections included), or kNone.
    int hitTest(Vec2 p) const;
    // The row for an item, if shown.
    Rect rowRect(int index) const;

    // Hover (a pen held above, or the mouse). True if it changed.
    bool hover(Vec2 p);
    bool leave();
    int hovered() const { return hovered_; }

    // Draws the panel. The selected item and the sketch being edited are marked.
    void draw(Canvas& canvas, TreeItem::Kind selectedKind, std::uint64_t selectedId, std::uint64_t editingSketch) const;

private:
    std::vector<TreeItem> items_;
    Vec2 origin_;
    double width_ = 0, row_ = 0, maxBottom_ = 0;
    bool collapsed_ = false;
    int hovered_ = kNone;
    int visibleRows() const;
};

}  // namespace pensketch
