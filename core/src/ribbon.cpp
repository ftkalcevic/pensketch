#include "pensketch/ribbon.h"

#include <algorithm>
#include <stdexcept>

namespace pensketch {

namespace {

const Color kBackground{0.945f, 0.945f, 0.935f, 1.f};
const Color kBorder{0.80f, 0.80f, 0.78f, 1.f};
const Color kSeparator{0.82f, 0.82f, 0.80f, 1.f};
const Color kHover{0.88f, 0.90f, 0.94f, 1.f};
const Color kChecked{0.80f, 0.87f, 0.97f, 1.f};
const Color kPressed{0.66f, 0.77f, 0.92f, 1.f};
const Color kAccent{0.16f, 0.42f, 0.80f, 1.f};
const Color kIcon{0.13f, 0.13f, 0.17f, 1.f};
const Color kDisabled{0.68f, 0.68f, 0.70f, 1.f};
const Color kCaption{0.45f, 0.45f, 0.48f, 1.f};

Rect rect(double x0, double y0, double x1, double y1) {
    Rect r;
    r.add({x0, y0});
    r.add({x1, y1});
    return r;
}

// Number of characters in a UTF-8 string (for rough label widths).
std::size_t utf8Length(const std::string& s) {
    std::size_t n = 0;
    for (unsigned char c : s) n += (c & 0xC0) != 0x80;
    return n;
}

}  // namespace

Ribbon::Ribbon(std::vector<RibbonGroup> groups, RibbonMetrics metrics) : groups_(std::move(groups)), m_(metrics) {}

const RibbonButton& Ribbon::button(int flat) const {
    if (flat < 0 || static_cast<std::size_t>(flat) >= boxes_.size()) throw std::out_of_range("ribbon button");
    const ButtonBox& b = boxes_[static_cast<std::size_t>(flat)];
    return groups_[static_cast<std::size_t>(b.group)].buttons[static_cast<std::size_t>(b.index)];
}

double Ribbon::buttonWidth(const RibbonButton& b) const {
    return std::max(m_.minButtonWidth, 12.0 + m_.charWidth * static_cast<double>(utf8Length(b.label)));
}

void Ribbon::layout(double width, double scale) {
    width_ = width;
    scale_ = scale;
    boxes_.clear();
    groupBoxes_.clear();
    const double s = scale, pad = m_.padding * s, gap = m_.groupGap * s;
    const std::size_t ng = groups_.size();

    // 1. Full: icons, labels and captions in one row.
    double full = 2 * pad + gap * static_cast<double>(ng > 0 ? ng - 1 : 0);
    for (const auto& g : groups_)
        for (const auto& b : g.buttons) full += buttonWidth(b) * s;
    if (full <= width) {
        style_ = Style::Full;
        const double bh = m_.buttonHeight * s, ch = m_.captionHeight * s;
        double x = pad;
        for (std::size_t gi = 0; gi < ng; ++gi) {
            const double gx = x;
            for (std::size_t bi = 0; bi < groups_[gi].buttons.size(); ++bi) {
                const double bw = buttonWidth(groups_[gi].buttons[bi]) * s;
                boxes_.push_back({rect(x, pad, x + bw, pad + bh), static_cast<int>(gi), static_cast<int>(bi)});
                x += bw;
            }
            groupBoxes_.push_back({rect(gx, pad, x, pad + bh + ch), rect(gx, pad + bh, x, pad + bh + ch)});
            x += gap;
        }
        height_ = pad + bh + ch + pad;
        pressed_ = hovered_ = -1;
        return;
    }

    // 2. Compact: icons only, one row if it fits, else groups wrapped.
    const double cb = m_.compactButton * s;
    double compact = 2 * pad + gap * static_cast<double>(ng > 0 ? ng - 1 : 0);
    for (const auto& g : groups_) compact += cb * static_cast<double>(g.buttons.size());
    style_ = compact <= width ? Style::Compact : Style::Wrapped;
    double x = pad, y = pad;
    for (std::size_t gi = 0; gi < ng; ++gi) {
        const double gw = cb * static_cast<double>(groups_[gi].buttons.size());
        if (x > pad && x + gw > width - pad) {  // the group goes on a new row
            x = pad;
            y += cb + pad;
        }
        double gx = x, gy = y;
        Rect gbox;
        for (std::size_t bi = 0; bi < groups_[gi].buttons.size(); ++bi) {
            if (x > pad && x + cb > width - pad) {  // a group wider than the window wraps inside
                gbox.addRect(rect(gx, gy, x, gy + cb));
                x = gx = pad;
                y += cb + pad;
                gy = y;
            }
            boxes_.push_back({rect(x, y, x + cb, y + cb), static_cast<int>(gi), static_cast<int>(bi)});
            x += cb;
        }
        gbox.addRect(rect(gx, gy, x, gy + cb));
        groupBoxes_.push_back({gbox, Rect{}});
        x += gap;
    }
    height_ = y + cb + pad;
    pressed_ = hovered_ = -1;
}

int Ribbon::hitTest(Vec2 p) const {
    for (std::size_t i = 0; i < boxes_.size(); ++i)
        if (boxes_[i].box.contains(p)) return static_cast<int>(i);
    return -1;
}

void Ribbon::press(Vec2 p) {
    pressed_ = hitTest(p);
    pressedEmpty_ = pressed_ < 0 && contains(p);
}

std::optional<int> Ribbon::release(Vec2 p, const RibbonStateQuery& state) {
    const int was = pressed_;
    pressed_ = -1;
    pressedEmpty_ = false;
    if (was < 0 || hitTest(p) != was) return std::nullopt;
    const int cmd = button(was).command;
    if (state && !state(cmd).enabled) return std::nullopt;
    return cmd;
}

bool Ribbon::hover(Vec2 p) {
    const int h = hitTest(p);
    if (h == hovered_) return false;
    hovered_ = h;
    return true;
}

bool Ribbon::leave() {
    if (hovered_ < 0) return false;
    hovered_ = -1;
    return true;
}

void Ribbon::draw(Canvas& canvas, const RibbonStateQuery& state) const {
    const double s = scale_;
    canvas.fillRect(rect(0, 0, width_, height_), kBackground);
    canvas.strokePolyline({{0, height_ - 0.5 * s}, {width_, height_ - 0.5 * s}}, kBorder, 1.0 * s, false);

    // Separators between groups on the same row.
    for (std::size_t gi = 1; gi < groupBoxes_.size(); ++gi) {
        const Rect& a = groupBoxes_[gi - 1].box;
        const Rect& b = groupBoxes_[gi].box;
        if (b.minX <= a.maxX || b.minY != a.minY) continue;
        const double x = 0.5 * (a.maxX + b.minX);
        canvas.strokePolyline({{x, b.minY + 4 * s}, {x, b.maxY - 4 * s}}, kSeparator, 1.0 * s, false);
    }

    for (std::size_t i = 0; i < boxes_.size(); ++i) {
        const ButtonBox& bb = boxes_[i];
        const RibbonButton& b = groups_[static_cast<std::size_t>(bb.group)].buttons[static_cast<std::size_t>(bb.index)];
        const RibbonButtonState st = state ? state(b.command) : RibbonButtonState{};
        const Rect face = bb.box.inflated(-1.5 * s);
        const bool isPressed = static_cast<int>(i) == pressed_ && st.enabled;
        if (isPressed) canvas.fillRoundedRect(face, 4 * s, kPressed);
        else if (st.checked) canvas.fillRoundedRect(face, 4 * s, kChecked);
        else if (static_cast<int>(i) == hovered_ && st.enabled) canvas.fillRoundedRect(face, 4 * s, kHover);
        if (st.checked) {  // an accent bar along the bottom as well, for a tool or mode that is on
            canvas.fillRoundedRect(rect(face.minX + 8 * s, face.maxY - 3 * s, face.maxX - 8 * s, face.maxY), 1.5 * s,
                                   kAccent);
        }
        const Color ink = st.enabled ? kIcon : kDisabled;
        if (style_ == Style::Full) {
            const double iconBottom = face.minY + (m_.iconSize + 12) * s;
            canvas.drawText(rect(face.minX, face.minY + 2 * s, face.maxX, iconBottom), b.glyph, m_.iconSize * s, ink,
                            Canvas::Font::Icons);
            canvas.drawText(rect(face.minX, iconBottom, face.maxX, face.maxY - 3 * s), b.label, m_.labelSize * s, ink,
                            Canvas::Font::Ui);
        } else {
            canvas.drawText(face, b.glyph, m_.iconSize * s, ink, Canvas::Font::Icons);
        }
    }

    if (style_ == Style::Full)
        for (std::size_t gi = 0; gi < groupBoxes_.size(); ++gi)
            canvas.drawText(groupBoxes_[gi].caption, groups_[gi].caption, m_.captionSize * s, kCaption, Canvas::Font::Ui);
}

bool Ribbon::setLabel(int command, const std::string& label) {
    bool changed = false;
    for (auto& g : groups_)
        for (auto& b : g.buttons)
            if (b.command == command && b.label != label) {
                b.label = label;
                changed = true;
            }
    return changed;
}

bool Ribbon::setGlyph(int command, const std::string& glyph) {
    bool changed = false;
    for (auto& g : groups_)
        for (auto& b : g.buttons)
            if (b.command == command && b.glyph != glyph) {
                b.glyph = glyph;
                changed = true;
            }
    return changed;
}

}  // namespace pensketch
