// A small floating bar of finger-sized buttons beside the selected piece
// (Line/Arc, Merge, Unconstrain, Delete). Platform-free like the ribbon:
// layout, hit testing, press and release, and drawing through Canvas.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "pensketch/canvas.h"
#include "pensketch/geometry.h"
#include "pensketch/ribbon.h"

namespace pensketch {

class ActionBar {
public:
    ActionBar() = default;
    explicit ActionBar(std::vector<RibbonButton> buttons) : buttons_(std::move(buttons)) {}
    // Changes the buttons (e.g. a label that says what a tap will do). A press
    // in progress is kept if the button under it is still there.
    void setButtons(std::vector<RibbonButton> buttons);

    // Places the bar just above `anchor` (the piece's screen bounds), or below
    // it when there is no room above, kept inside `viewport`. `buttonPx` is
    // the size of a square button (at least ~11 mm on the glass for a finger).
    void layout(const Rect& anchor, double buttonPx, const Rect& viewport);
    void hide() { boxes_.clear(); pressed_ = -1; }
    bool visible() const { return !boxes_.empty(); }
    Rect box() const;
    bool contains(Vec2 p) const { return visible() && box().inflated(2.0).contains(p); }
    int hitTest(Vec2 p) const;  // button index or -1

    void press(Vec2 p);
    // The command of the button released on, if it was pressed there and is enabled.
    std::optional<int> release(Vec2 p, const RibbonStateQuery& state);
    void cancelPress() { pressed_ = -1; }

    void draw(Canvas& canvas, const RibbonStateQuery& state) const;
    const std::vector<Rect>& buttonBoxes() const { return boxes_; }

private:
    std::vector<RibbonButton> buttons_;
    std::vector<Rect> boxes_;
    double size_ = 0;
    int pressed_ = -1;
};

}  // namespace pensketch
