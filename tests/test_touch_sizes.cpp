// Finger-sized suggestion labels: sizes in millimetres on the glass.
#include <cmath>

#include "pensketch/ink_controller.h"
#include "pensketch/sketch_io.h"
#include "pensketch/touch_sizes.h"
#include "testing.h"

using namespace pensketch;

TEST(TouchSizes, LabelsAreSizedInMillimetresOnTheGlass) {
    const ViewTransform view(96);
    // A tablet panel: 8 screen pixels per millimetre.
    const LabelSizes s = labelSizes(8.0, view);
    CHECK_NEAR(s.suggestionRadiusPx, 0.5 * 8.5 * 8.0, 1e-9);  // 8.5 mm across
    CHECK_NEAR(s.constraintRadiusPx, 0.5 * 5.0 * 8.0, 1e-9);
    // In the document: the view maps 96 px per inch at zoom 1.
    CHECK_NEAR(s.suggestionRadiusDocMm, s.suggestionRadiusPx * 25.4 / 96.0, 1e-9);
    CHECK_NEAR(s.tapRadiusDocMm, 0.5 * 11.0 * 8.0 * 25.4 / 96.0, 1e-9);  // an 11 mm touch target
}

TEST(TouchSizes, ZoomKeepsLabelsTheSameOnScreen) {
    ViewTransform view(96);
    const LabelSizes a = labelSizes(6.0, view);
    view.setZoom(2.0);
    const LabelSizes b = labelSizes(6.0, view);
    CHECK_NEAR(b.suggestionRadiusPx, a.suggestionRadiusPx, 1e-9);
    CHECK_NEAR(b.suggestionRadiusDocMm, 0.5 * a.suggestionRadiusDocMm, 1e-9);
    CHECK_NEAR(b.tapRadiusDocMm, 0.5 * a.tapRadiusDocMm, 1e-9);
}

TEST(TouchSizes, NeverTinyAndSafeWithoutAScreenSize) {
    const ViewTransform view(96);
    CHECK(labelSizes(0.5, view).suggestionRadiusPx >= 9.0);  // a nonsense size still gives a usable label
    CHECK(labelSizes(0.0, view).suggestionRadiusPx > 0.0);   // unknown: falls back to 96 DPI
}

TEST(TouchSizes, TapTargetIsBiggerThanTheLabel) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    const ViewTransform view(96);
    const LabelSizes s = labelSizes(8.0, view);
    ink.labelRadiusMm = s.suggestionRadiusDocMm;
    ink.tapRadiusMm = s.tapRadiusDocMm;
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
    // Just outside the drawn label but inside the touch target: still a hit.
    const Vec2 tap = label + Vec2{1.2 * s.suggestionRadiusDocMm, 0};
    CHECK(s.tapRadiusDocMm > 1.2 * s.suggestionRadiusDocMm);
    const bool before = ink.suggestions()[0].accepted;
    CHECK(ink.toggleSuggestionAt(tap));
    CHECK(ink.suggestions()[0].accepted != before);
}

TEST(TouchSizes, BigLabelsDoNotOverlapOnFranksSheet) {
    Document doc = loadFromFile(std::filesystem::path(PENSKETCH_TEST_DATA) / "frank_sample2.json");
    doc.setGeometry({}, {});
    UndoStack undo;
    InkController ink(doc, undo);
    const LabelSizes s = labelSizes(8.0, ViewTransform(96));
    ink.labelRadiusMm = s.suggestionRadiusDocMm;
    ink.tapRadiusMm = s.tapRadiusDocMm;
    ink.cleanUp();
    const auto labels = ink.suggestionLabels();
    CHECK(labels.size() > 50);
    int overlaps = 0;
    for (std::size_t i = 0; i < labels.size(); ++i)
        for (std::size_t j = i + 1; j < labels.size(); ++j)
            if (distance(labels[i], labels[j]) < 2.0 * s.suggestionRadiusDocMm - 1e-9) ++overlaps;
    CHECK_EQ(overlaps, 0);
}
