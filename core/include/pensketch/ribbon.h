// A strip of large buttons along the top of the window, for pen and finger
// use (a tablet with no keyboard). This is the platform-free part: the
// buttons and groups, layout for a given width and screen scale, hit
// testing, press/hover state, and drawing through Canvas. The platform layer
// feeds it pointer positions and runs the command a button returns.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "pensketch/canvas.h"
#include "pensketch/geometry.h"

namespace pensketch {

struct RibbonButton {
    int command = 0;     // the app's command id (the same one the menu uses)
    std::string label;   // short, UTF-8
    std::string glyph;   // icon: one character of the icon font, UTF-8
    // The tooltip: what it does (one line), its key if it has one, and why it
    // may be greyed out ("select a sketch first").
    std::string tip;
    std::string key;
    std::string whyDisabled;
};

struct RibbonGroup {
    std::string caption;
    std::vector<RibbonButton> buttons;
};

// What the app says about a command right now.
struct RibbonButtonState {
    bool enabled = true;
    bool checked = false;  // a tool, mode or setting that is on
};
using RibbonStateQuery = std::function<RibbonButtonState(int command)>;

// Sizes in device-independent pixels; layout multiplies them by the scale
// (DPI / 96).
struct RibbonMetrics {
    double buttonHeight = 60;    // icon and label
    double minButtonWidth = 56;
    double charWidth = 6.4;      // rough label width per character, for button widths
    double compactButton = 48;   // icon only, when labels don't fit
    double captionHeight = 16;
    double groupGap = 9;         // between groups (a separator line sits in the middle)
    double padding = 4;
    double iconSize = 26;        // icon font size
    double labelSize = 11.5;
    double captionSize = 10.5;
};

class Ribbon {
public:
    enum class Style : std::uint8_t {
        Full,     // icons, labels and group captions in one row
        Compact,  // icons only, one row
        Wrapped,  // icons only, groups wrapped onto several rows
    };

    struct ButtonBox {
        Rect box;
        int group = 0;
        int index = 0;  // within the group
    };
    struct GroupBox {
        Rect box;      // the buttons and caption
        Rect caption;  // empty when captions are hidden
    };

    Ribbon() = default;
    explicit Ribbon(std::vector<RibbonGroup> groups, RibbonMetrics metrics = {});

    // Lays the buttons out across `width` pixels at `scale` pixels per DIP:
    // full if everything fits, else icons only, else wrapped onto more rows.
    void layout(double width, double scale);

    Style style() const { return style_; }
    double height() const { return height_; }  // pixels; the canvas starts below this
    bool contains(Vec2 p) const { return p.y >= 0 && p.y < height_ && p.x >= 0 && p.x < width_; }

    const std::vector<RibbonGroup>& groups() const { return groups_; }
    const std::vector<ButtonBox>& buttons() const { return boxes_; }
    const std::vector<GroupBox>& groupBoxes() const { return groupBoxes_; }
    const RibbonButton& button(int flat) const;
    // Changes a button's label (e.g. to show the current font); call layout() after.
    // Returns true if it changed.
    bool setLabel(int command, const std::string& label);
    // Changes a button's icon (a toggle that shows its other state). True if it changed.
    bool setGlyph(int command, const std::string& glyph);

    // The button under p (an index into buttons()), or -1.
    int hitTest(Vec2 p) const;

    // Pointer handling. A command runs on release over the same button it
    // was pressed on, if that button is enabled; sliding off cancels.
    void press(Vec2 p);
    std::optional<int> release(Vec2 p, const RibbonStateQuery& state);
    void cancelPress() {
        pressed_ = -1;
        longPressed_ = false;
        if (tipByPress_) hideTip();
    }
    // Hover (mouse, or a pen held above the screen). Returns true if it changed.
    bool hover(Vec2 p);
    bool leave();
    int pressed() const { return pressed_; }
    int hovered() const { return hovered_; }
    bool pressing() const { return pressed_ >= 0 || pressedEmpty_; }

    // Draws the strip at the top of the canvas.
    void draw(Canvas& canvas, const RibbonStateQuery& state) const;

    // ---- Tooltips ----
    // Shown after a pen or mouse has hovered over a button for hoverMs, or a
    // finger has held it for pressMs (that press then doesn't run the
    // button); hidden after showMs, when the pointer leaves, or on a tap.
    struct TipTiming {
        double hoverMs = 500, pressMs = 600, showMs = 5000;
    };
    TipTiming tipTiming;
    void hoverTip(Vec2 p, double nowMs);      // pen in range or mouse, not pressed
    void pressTip(Vec2 p, double nowMs);      // a finger down on the ribbon
    bool tickTip(double nowMs);               // true when the tooltip appeared or went
    void hideTip();
    bool tipPending() const { return tipCandidate_ >= 0; }
    int tipButton() const { return tipVisible_ ? tipCandidate_ : -1; }
    bool tipFromPress() const { return tipByPress_; }
    // The tooltip's lines for a button: "Name (key)" then what it does, or
    // why it is greyed out.
    std::vector<std::string> tipLines(int flat, bool enabled) const;
    // Draws the tooltip (if shown) below its button, clear of a finger
    // (fingerGapPx) or a pen, kept on the canvas (width, height).
    void drawTip(Canvas& canvas, const RibbonStateQuery& state, double textPx, double fingerGapPx, Vec2 canvasSize) const;

private:
    double buttonWidth(const RibbonButton& b) const;

    std::vector<RibbonGroup> groups_;
    RibbonMetrics m_;
    std::vector<ButtonBox> boxes_;
    std::vector<GroupBox> groupBoxes_;
    Style style_ = Style::Full;
    double width_ = 0, height_ = 0, scale_ = 1;
    int pressed_ = -1;
    bool pressedEmpty_ = false;  // pressed on the strip but not on a button
    int hovered_ = -1;
    int tipCandidate_ = -1;
    double tipSince_ = 0;
    bool tipVisible_ = false;
    bool tipByPress_ = false;
    bool longPressed_ = false;  // the press showed a tooltip: its release does nothing
};

}  // namespace pensketch
