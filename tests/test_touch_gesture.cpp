// Fingers that don't draw: tap a label, drag to pan, two fingers to pinch.
#include "pensketch/ink_controller.h"
#include "pensketch/touch_gesture.h"
#include "testing.h"

using namespace pensketch;

TEST(TouchGesture, TapOnALabelIsATapAndDoesNotPan) {
    TouchGesture g;
    g.params.slopPx = 20;
    CHECK(g.down(1, {100, 100}, 0, true));
    const auto m = g.move(1, {108, 95}, 50);  // a finger wobbles a little
    CHECK(!m.changed());
    const auto u = g.up(1, {110, 96}, 120);
    CHECK(u.tap.has_value());
    CHECK_NEAR(u.tap->x, 100.0, 1e-9);
    CHECK_NEAR(u.tap->y, 100.0, 1e-9);
    CHECK(!u.changed());
    CHECK_EQ(g.fingers(), static_cast<std::size_t>(0));
}

TEST(TouchGesture, DragFromALabelPans) {
    TouchGesture g;
    g.params.slopPx = 20;
    g.down(1, {100, 100}, 0, true);
    const auto m = g.move(1, {150, 100}, 50);
    CHECK_NEAR(m.pan.x, 50.0, 1e-9);  // the whole way from where it went down: the page follows the finger
    CHECK(!g.tapPending());
    const auto m2 = g.move(1, {160, 110}, 60);
    CHECK_NEAR(m2.pan.x, 10.0, 1e-9);
    CHECK_NEAR(m2.pan.y, 10.0, 1e-9);
    // Back where it started and lifted: still not a tap.
    g.move(1, {100, 100}, 70);
    CHECK(!g.up(1, {100, 100}, 80).tap.has_value());
}

TEST(TouchGesture, OffALabelPansStraightAwayAndNeverTaps) {
    TouchGesture g;
    g.params.slopPx = 20;
    g.down(1, {100, 100}, 0, false);
    const auto m = g.move(1, {103, 100}, 10);
    CHECK_NEAR(m.pan.x, 3.0, 1e-9);  // no dead zone when there is nothing to tap
    CHECK(!g.up(1, {103, 100}, 20).tap.has_value());
}

TEST(TouchGesture, SecondFingerCancelsTheTapAndPinches) {
    TouchGesture g;
    g.params.slopPx = 20;
    g.down(1, {100, 100}, 0, true);
    CHECK(g.tapPending());
    g.down(2, {200, 100}, 30, false);
    CHECK(!g.tapPending());
    const auto m = g.move(2, {300, 100}, 40);  // spread to twice the distance
    CHECK_NEAR(m.zoom, 2.0, 1e-9);
    CHECK_NEAR(m.zoomCentre.x, 200.0, 1e-9);
    CHECK(!g.up(1, {100, 100}, 50).tap.has_value());
    CHECK(!g.up(2, {300, 100}, 60).tap.has_value());
    CHECK(g.down(3, {0, 0}, 70, false));  // fingers free again
}

TEST(TouchGesture, ThirdFingerIsIgnoredAndALongPressIsNotATap) {
    TouchGesture g;
    g.down(1, {0, 0}, 0, false);
    g.down(2, {100, 0}, 0, false);
    CHECK(!g.down(3, {50, 50}, 0, true));
    CHECK(!g.tracking(3));

    TouchGesture h;
    h.params.maxTapMs = 500;
    h.down(7, {10, 10}, 0, true);
    CHECK(!h.up(7, {10, 10}, 900).tap.has_value());
    h.down(8, {10, 10}, 1000, true);
    h.cancel(8);
    CHECK(!h.tapPending());
    CHECK_EQ(h.fingers(), static_cast<std::size_t>(0));
}

TEST(TouchGesture, LabelHitTestDoesNotToggle) {
    // The platform asks "is this on a label?" before choosing tap or pan.
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    CHECK(!ink.suggestionAt({0, 0}).has_value());  // no suggestions: nothing to tap
    // A rough L so there is something to suggest.
    for (const auto& seg : {std::make_pair(Vec2{0, 0}, Vec2{60, 1.5}), std::make_pair(Vec2{60, 1.5}, Vec2{61, 40})}) {
        Stroke st;
        for (int i = 0; i <= 40; ++i) {
            StrokePoint p;
            p.pos = seg.first + (seg.second - seg.first) * (i / 40.0);
            p.timeMs = i * 8.0;
            p.pressure = 0.6;
            st.points.push_back(p);
        }
        doc.add(st);
    }
    ink.cleanUp();
    CHECK(!ink.suggestions().empty());
    if (ink.suggestions().empty()) return;
    const Vec2 label = ink.suggestionLabels()[0];
    const bool before = ink.suggestions()[0].accepted;
    const auto hit = ink.suggestionAt(label);
    CHECK(hit.has_value() && *hit == 0);
    CHECK_EQ(ink.suggestions()[0].accepted, before);  // asking doesn't switch it
    CHECK(!ink.suggestionAt(label + Vec2{200, 200}).has_value());
}
