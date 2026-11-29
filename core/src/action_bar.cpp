#include "pensketch/action_bar.h"

#include <algorithm>

namespace pensketch {

namespace {
const Color kBarBack{0.97f, 0.97f, 0.96f, 0.97f};
const Color kBarBorder{0.62f, 0.66f, 0.74f, 1.f};
const Color kBarPressed{0.66f, 0.77f, 0.92f, 1.f};
const Color kBarIcon{0.13f, 0.13f, 0.17f, 1.f};
const Color kBarDisabled{0.70f, 0.70f, 0.72f, 1.f};

Rect rect(double x0, double y0, double x1, double y1) {
    Rect r;
    r.add({x0, y0});
    r.add({x1, y1});
    return r;
}
}  // namespace

void ActionBar::setButtons(std::vector<RibbonButton> buttons) {
    if (pressed_ >= 0 && (static_cast<std::size_t>(pressed_) >= buttons.size() ||
                          buttons[static_cast<std::size_t>(pressed_)].command !=
                              buttons_[static_cast<std::size_t>(pressed_)].command))
        pressed_ = -1;
    buttons_ = std::move(buttons);
}

void ActionBar::layout(const Rect& anchor, double buttonPx, const Rect& viewport) {
    // A press in progress survives a re-layout (the app lays the bar out on every paint).
    boxes_.clear();
    if (buttons_.empty() || anchor.empty()) return;
    size_ = buttonPx;
    const double gap = buttonPx * 0.12, pad = buttonPx * 0.1;
    // A button with no icon shows its label large (a recognized word): as wide as it needs.
    std::vector<double> widths;
    double total = 0;
    for (const auto& b : buttons_) {
        double bw = buttonPx;
        if (b.glyph.empty()) {
            std::size_t chars = 0;
            for (unsigned char c : b.label)
                if ((c & 0xC0) != 0x80) ++chars;
            bw = std::max(buttonPx, (0.24 * static_cast<double>(chars) + 0.5) * buttonPx);
        }
        widths.push_back(bw);
        total += bw;
    }
    const double w = total + 2 * pad;
    const double h = buttonPx + 2 * pad;
    double x = 0.5 * (anchor.minX + anchor.maxX) - 0.5 * w;
    double y = anchor.minY - gap - h;  // above the piece
    if (!viewport.empty()) {
        if (y < viewport.minY) y = anchor.maxY + gap;  // no room: below it
        if (y + h > viewport.maxY) y = std::max(viewport.minY, viewport.maxY - h);
        x = std::clamp(x, viewport.minX, std::max(viewport.minX, viewport.maxX - w));
    }
    double bx = x + pad;
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        boxes_.push_back(rect(bx, y + pad, bx + widths[i], y + pad + buttonPx));
        bx += widths[i];
    }
}

Rect ActionBar::box() const {
    if (boxes_.empty()) return {};
    const double pad = size_ * 0.1;
    return rect(boxes_.front().minX - pad, boxes_.front().minY - pad, boxes_.back().maxX + pad,
                boxes_.back().maxY + pad);
}

int ActionBar::hitTest(Vec2 p) const {
    for (std::size_t i = 0; i < boxes_.size(); ++i)
        if (boxes_[i].contains(p)) return static_cast<int>(i);
    return -1;
}

void ActionBar::press(Vec2 p) { pressed_ = hitTest(p); }

std::optional<int> ActionBar::release(Vec2 p, const RibbonStateQuery& state) {
    const int was = pressed_;
    pressed_ = -1;
    if (was < 0 || hitTest(p) != was) return std::nullopt;
    const int cmd = buttons_[static_cast<std::size_t>(was)].command;
    if (state && !state(cmd).enabled) return std::nullopt;
    return cmd;
}

void ActionBar::draw(Canvas& canvas, const RibbonStateQuery& state) const {
    if (boxes_.empty()) return;
    const Rect b = box();
    canvas.fillRoundedRect(b.inflated(1.0), size_ * 0.18, kBarBorder);
    canvas.fillRoundedRect(b, size_ * 0.16, kBarBack);
    for (std::size_t i = 0; i < boxes_.size(); ++i) {
        const RibbonButton& btn = buttons_[i];
        const RibbonButtonState st = state ? state(btn.command) : RibbonButtonState{};
        const Rect face = boxes_[i].inflated(-size_ * 0.04);
        if (static_cast<int>(i) == pressed_ && st.enabled) canvas.fillRoundedRect(face, size_ * 0.12, kBarPressed);
        const Color ink = st.enabled ? kBarIcon : kBarDisabled;
        if (btn.glyph.empty()) {
            canvas.drawText(face, btn.label, size_ * 0.36, ink, Canvas::Font::Ui);
            continue;
        }
        const double labelH = size_ * 0.26;
        canvas.drawText(rect(face.minX, face.minY, face.maxX, face.maxY - labelH), btn.glyph, size_ * 0.42, ink,
                        Canvas::Font::Icons);
        canvas.drawText(rect(face.minX, face.maxY - labelH - size_ * 0.04, face.maxX, face.maxY), btn.label,
                        size_ * 0.18, ink, Canvas::Font::Ui);
    }
}

}  // namespace pensketch
