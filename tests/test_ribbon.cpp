// The ribbon's layout, hit testing and press handling (the platform-free part).
#include <string>
#include <vector>

#include "pensketch/ribbon.h"
#include "testing.h"

using namespace pensketch;

namespace {

std::vector<RibbonGroup> sampleGroups() {
    return {
        {"File", {{1, "New", "a"}, {2, "Open", "b"}, {3, "Save", "c"}}},
        {"Edit", {{4, "Undo", "d"}, {5, "Redo", "e"}}},
        {"View", {{6, "Ink", "f"}, {7, "Geometry", "g"}, {8, "Zoom in", "h"}, {9, "Zoom out", "i"}}},
    };
}

bool overlap(const Rect& a, const Rect& b) {
    return a.minX < b.maxX - 1e-9 && b.minX < a.maxX - 1e-9 && a.minY < b.maxY - 1e-9 && b.minY < a.maxY - 1e-9;
}

void checkNoOverlapsAndInside(const Ribbon& r, double width) {
    const auto& bs = r.buttons();
    for (std::size_t i = 0; i < bs.size(); ++i) {
        CHECK(bs[i].box.minX >= 0 && bs[i].box.maxX <= width + 1e-9);
        CHECK(bs[i].box.minY >= 0 && bs[i].box.maxY <= r.height() + 1e-9);
        for (std::size_t j = i + 1; j < bs.size(); ++j) CHECK(!overlap(bs[i].box, bs[j].box));
    }
}

struct TextRecorder : Canvas {
    std::vector<std::string> texts;
    int rects = 0;
    void fillPolygon(const std::vector<Vec2>&, const Color&) override { ++rects; }
    void strokeCircle(Vec2, double, const Color&, double) override {}
    void strokePolyline(const std::vector<Vec2>&, const Color&, double, bool) override {}
    void fillCircle(Vec2, double, const Color&) override {}
    void drawLabel(Vec2, double, const std::string&, const Color&, const Color&) override {}
    void drawText(const Rect&, const std::string& t, double, const Color&, Font) override { texts.push_back(t); }
};

}  // namespace

TEST(Ribbon, FullLayoutWhenWide) {
    Ribbon r(sampleGroups());
    r.layout(2000, 1.0);
    CHECK(r.style() == Ribbon::Style::Full);
    CHECK_EQ(r.buttons().size(), std::size_t(9));
    checkNoOverlapsAndInside(r, 2000);
    // Large touch targets: at least 48 DIP each way.
    for (const auto& b : r.buttons()) {
        CHECK(b.box.width() >= 48);
        CHECK(b.box.height() >= 48);
    }
    CHECK_EQ(r.groupBoxes().size(), std::size_t(3));
    CHECK(!r.groupBoxes()[0].caption.empty());
}

TEST(Ribbon, ScalesWithDpi) {
    Ribbon a(sampleGroups()), b(sampleGroups());
    a.layout(4000, 1.0);
    b.layout(4000, 2.0);
    CHECK_NEAR(b.height(), 2 * a.height(), 1e-9);
    CHECK_NEAR(b.buttons()[0].box.width(), 2 * a.buttons()[0].box.width(), 1e-9);
}

TEST(Ribbon, NarrowDropsLabelsThenWraps) {
    Ribbon r(sampleGroups());
    r.layout(2000, 1.0);
    const double fullHeight = r.height();

    r.layout(500, 1.0);  // 9 icon-only buttons of 48 plus gaps fit in 500
    CHECK(r.style() == Ribbon::Style::Compact);
    CHECK(r.height() < fullHeight);
    checkNoOverlapsAndInside(r, 500);

    r.layout(250, 1.0);
    CHECK(r.style() == Ribbon::Style::Wrapped);
    CHECK(r.height() > 48 * 2);
    checkNoOverlapsAndInside(r, 250);

    r.layout(100, 1.0);  // narrower than one group: buttons wrap inside it
    CHECK_EQ(r.buttons().size(), std::size_t(9));
    checkNoOverlapsAndInside(r, 100);
}

TEST(Ribbon, HitTestFindsButtons) {
    Ribbon r(sampleGroups());
    r.layout(2000, 1.0);
    for (std::size_t i = 0; i < r.buttons().size(); ++i) {
        const Rect& b = r.buttons()[i].box;
        CHECK_EQ(r.hitTest({0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY)}), static_cast<int>(i));
    }
    CHECK_EQ(r.button(3).command, 4);  // Undo, first in the second group
    CHECK_EQ(r.hitTest({1990, 5}), -1);  // the strip, but no button
    CHECK(r.contains({1990, 5}));
    CHECK(!r.contains({10, r.height() + 1}));  // the page below
}

TEST(Ribbon, CommandRunsOnReleaseOverTheSameButton) {
    Ribbon r(sampleGroups());
    r.layout(2000, 1.0);
    const Rect a = r.buttons()[0].box, b = r.buttons()[1].box;
    const Vec2 pa{0.5 * (a.minX + a.maxX), 0.5 * (a.minY + a.maxY)};
    const Vec2 pb{0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY)};

    r.press(pa);
    CHECK_EQ(r.pressed(), 0);
    auto cmd = r.release(pa, {});
    CHECK(cmd.has_value());
    if (cmd) CHECK_EQ(*cmd, 1);
    CHECK_EQ(r.pressed(), -1);

    // Slide off before lifting: nothing runs.
    r.press(pa);
    CHECK(!r.release(pb, {}).has_value());

    // Released below the ribbon (on the page): nothing runs.
    r.press(pa);
    CHECK(!r.release({pa.x, r.height() + 50}, {}).has_value());
}

TEST(Ribbon, DisabledButtonsDoNothing) {
    Ribbon r(sampleGroups());
    r.layout(2000, 1.0);
    const Rect u = r.buttons()[3].box;  // Undo
    const Vec2 p{0.5 * (u.minX + u.maxX), 0.5 * (u.minY + u.maxY)};
    const RibbonStateQuery state = [](int cmd) {
        RibbonButtonState s;
        s.enabled = cmd != 4;
        return s;
    };
    r.press(p);
    CHECK(!r.release(p, state).has_value());
}

TEST(Ribbon, HoverTracksTheButtonUnderneath) {
    Ribbon r(sampleGroups());
    r.layout(2000, 1.0);
    const Rect b = r.buttons()[2].box;
    CHECK(r.hover({0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY)}));
    CHECK_EQ(r.hovered(), 2);
    CHECK(!r.hover({0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY)}));  // no change
    CHECK(r.leave());
    CHECK_EQ(r.hovered(), -1);
}

TEST(Ribbon, DrawsIconsLabelsAndCaptions) {
    Ribbon r(sampleGroups());
    TextRecorder full;
    r.layout(2000, 1.0);
    r.draw(full, {});
    CHECK_EQ(full.texts.size(), std::size_t(9 * 2 + 3));  // icon + label per button, one caption per group
    TextRecorder compact;
    r.layout(500, 1.0);
    r.draw(compact, {});
    CHECK_EQ(compact.texts.size(), std::size_t(9));  // icons only
    CHECK(compact.rects > 0);                        // the background (through fillPolygon by default)
}

TEST(Ribbon, AToggleShowsItsOtherState) {
    // A toggle such as Full screen: checked when on, with its own label and icon.
    Ribbon r(sampleGroups());
    r.layout(1200, 96);
    CHECK(r.setLabel(7, "Exit full"));
    CHECK(r.setGlyph(7, "z"));
    CHECK(!r.setGlyph(7, "z"));  // no change
    r.layout(1200, 96);
    bool found = false;
    for (const auto& g : r.groups())
        for (const auto& b : g.buttons)
            if (b.command == 7) {
                found = true;
                CHECK_EQ(b.label, std::string("Exit full"));
                CHECK_EQ(b.glyph, std::string("z"));
            }
    CHECK(found);
    // Pressing it runs the same command either way; the state comes from the app.
    const auto state = [](int cmd) {
        RibbonButtonState s;
        s.checked = cmd == 7;
        return s;
    };
    int flat = -1;
    for (std::size_t i = 0; i < r.buttons().size(); ++i)
        if (r.button(static_cast<int>(i)).command == 7) flat = static_cast<int>(i);
    CHECK(flat >= 0);
    const Rect box = r.buttons()[static_cast<std::size_t>(flat)].box;
    const Vec2 c{0.5 * (box.minX + box.maxX), 0.5 * (box.minY + box.maxY)};
    r.press(c);
    const auto cmd = r.release(c, state);
    CHECK(cmd.has_value() && *cmd == 7);
    CHECK(r.setLabel(7, "Geometry") && r.setGlyph(7, "g"));  // and back
}

// ---- Tooltips ----

namespace {
Ribbon tipRibbon() {
    Ribbon r({{"G", {{1, "One", "a", "Does the first thing", "Ctrl+1", ""},
                     {2, "Two", "b", "Does the second thing", "", "pick something first"}}}});
    r.layout(1000, 1.0);
    return r;
}
}  // namespace

TEST(Ribbon, TooltipAfterHoverAndGoesAway) {
    Ribbon r = tipRibbon();
    const Rect b0 = r.buttons()[0].box;
    const Vec2 p{0.5 * (b0.minX + b0.maxX), 0.5 * (b0.minY + b0.maxY)};
    r.hoverTip(p, 1000);
    CHECK(r.tipPending());
    CHECK(!r.tickTip(1300));
    CHECK_EQ(r.tipButton(), -1);
    CHECK(r.tickTip(1550));  // shown after 500 ms
    CHECK_EQ(r.tipButton(), 0);
    r.hoverTip(p, 1600);     // still on it: no change
    CHECK_EQ(r.tipButton(), 0);
    CHECK(r.tickTip(6600));  // gone after a few seconds
    CHECK_EQ(r.tipButton(), -1);
    // A tap puts it away.
    r.hoverTip(p, 7000);
    r.tickTip(7600);
    CHECK_EQ(r.tipButton(), 0);
    r.press(p);
    CHECK_EQ(r.tipButton(), -1);
    // Lines: name and key, then what it does; greyed out: why.
    const auto on = r.tipLines(0, true);
    CHECK_EQ(on.size(), std::size_t(2));
    CHECK(on[0].find("Ctrl+1") != std::string::npos);
    CHECK_EQ(on[1], std::string("Does the first thing"));
    const auto off = r.tipLines(1, false);
    CHECK(off[1].find("pick something first") != std::string::npos);
}

TEST(Ribbon, LongPressShowsTheTooltipWithoutPressing) {
    Ribbon r = tipRibbon();
    const Rect b1 = r.buttons()[1].box;
    const Vec2 p{0.5 * (b1.minX + b1.maxX), 0.5 * (b1.minY + b1.maxY)};
    auto all = [](int) { return RibbonButtonState{}; };
    // A short press runs the button.
    r.press(p);
    r.pressTip(p, 0);
    r.tickTip(300);
    CHECK_EQ(r.tipButton(), -1);
    CHECK(r.release(p, all).has_value());
    // A long press shows the tooltip, and the release does nothing.
    r.press(p);
    r.pressTip(p, 1000);
    CHECK(r.tickTip(1650));
    CHECK_EQ(r.tipButton(), 1);
    CHECK(r.tipFromPress());
    CHECK(!r.release(p, all).has_value());
    // Slid off before the time: no tooltip.
    r.press(p);
    r.pressTip(p, 2000);
    r.cancelPress();
    CHECK(!r.tickTip(2700));
    CHECK_EQ(r.tipButton(), -1);
}
