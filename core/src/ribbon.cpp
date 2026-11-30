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
        hideTip();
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
    hideTip();
}

int Ribbon::hitTest(Vec2 p) const {
    for (std::size_t i = 0; i < boxes_.size(); ++i)
        if (boxes_[i].box.contains(p)) return static_cast<int>(i);
    return -1;
}

void Ribbon::press(Vec2 p) {
    hideTip();  // a tap puts a hover tooltip away (a finger's press may start its own)
    longPressed_ = false;
    pressed_ = hitTest(p);
    pressedEmpty_ = pressed_ < 0 && contains(p);
}

std::optional<int> Ribbon::release(Vec2 p, const RibbonStateQuery& state) {
    const int was = pressed_;
    pressed_ = -1;
    pressedEmpty_ = false;
    if (longPressed_) {  // a long press showed the tooltip: the button doesn't run
        longPressed_ = false;
        return std::nullopt;
    }
    if (tipByPress_) hideTip();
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

void Ribbon::hoverTip(Vec2 p, double nowMs) {
    const int h = hitTest(p);
    if (h == tipCandidate_ && !tipByPress_) return;
    tipCandidate_ = h;
    tipSince_ = nowMs;
    tipVisible_ = false;
    tipByPress_ = false;
}

void Ribbon::pressTip(Vec2 p, double nowMs) {
    tipCandidate_ = hitTest(p);
    tipSince_ = nowMs;
    tipVisible_ = false;
    tipByPress_ = true;
    longPressed_ = false;
}

bool Ribbon::tickTip(double nowMs) {
    if (tipCandidate_ < 0) return false;
    if (!tipVisible_) {
        if (tipByPress_ && pressed_ != tipCandidate_) {  // slid off, or let go: no tooltip
            tipCandidate_ = -1;
            return false;
        }
        if (nowMs - tipSince_ >= (tipByPress_ ? tipTiming.pressMs : tipTiming.hoverMs)) {
            tipVisible_ = true;
            tipSince_ = nowMs;
            if (tipByPress_) longPressed_ = true;
            return true;
        }
        return false;
    }
    if (nowMs - tipSince_ >= tipTiming.showMs) {
        tipVisible_ = false;
        tipCandidate_ = -1;
        return true;
    }
    return false;
}

void Ribbon::hideTip() {
    tipCandidate_ = -1;
    tipVisible_ = false;
    tipByPress_ = false;
}

std::vector<std::string> Ribbon::tipLines(int flat, bool enabled) const {
    if (flat < 0 || static_cast<std::size_t>(flat) >= boxes_.size()) return {};
    const RibbonButton& b = button(flat);
    std::string title = b.label;
    if (!b.key.empty()) title += "   (" + b.key + ")";
    std::vector<std::string> out{title};
    if (!enabled && !b.whyDisabled.empty()) out.push_back("Not now: " + b.whyDisabled);
    else if (!b.tip.empty()) out.push_back(b.tip);
    return out;
}

void Ribbon::drawTip(Canvas& canvas, const RibbonStateQuery& state, double textPx, double fingerGapPx,
                     Vec2 canvasSize) const {
    const int flat = tipButton();
    if (flat < 0) return;
    const RibbonButton& b = button(flat);
    const bool enabled = state ? state(b.command).enabled : true;
    const auto lines = tipLines(flat, enabled);
    if (lines.empty()) return;
    std::size_t longest = 0;
    for (const auto& l : lines) longest = std::max(longest, utf8Length(l));
    const double pad = 0.6 * textPx, lineH = 1.45 * textPx;
    const double w = std::min(canvasSize.x - 8, 0.5 * textPx * static_cast<double>(longest) + 2 * pad);
    const double h = lineH * static_cast<double>(lines.size()) + 2 * pad - 0.3 * textPx;
    // Below its button, clear of the hand (a finger) or the pen tip; on the canvas.
    const Rect bb = boxes_[static_cast<std::size_t>(flat)].box;
    double x = 0.5 * (bb.minX + bb.maxX) - 0.5 * w;
    double y = std::max(bb.maxY, height_) + (tipByPress_ ? fingerGapPx : 0.4 * textPx);
    x = std::clamp(x, 4.0, std::max(4.0, canvasSize.x - 4 - w));
    if (y + h > canvasSize.y - 4) y = std::max(4.0, canvasSize.y - 4 - h);
    const Rect box = rect(x, y, x + w, y + h);
    canvas.fillRoundedRect(box.inflated(1.0), 0.35 * textPx, Color{0.25f, 0.25f, 0.28f, 0.35f});  // a soft edge
    canvas.fillRoundedRect(box, 0.35 * textPx, Color{1.f, 1.f, 0.97f, 0.98f});
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const double ly = y + pad + lineH * static_cast<double>(i);
        canvas.drawTextLeft(rect(x + pad, ly, x + w - pad, ly + lineH), lines[i], i == 0 ? textPx : 0.92 * textPx,
                            i == 0 ? kIcon : (enabled ? Color{0.25f, 0.25f, 0.30f, 1.f} : Color{0.70f, 0.30f, 0.15f, 1.f}),
                            {}, i == 0);
    }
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
