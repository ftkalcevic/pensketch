#include "pensketch/view_transform.h"
#include "testing.h"

using namespace pensketch;

TEST(ViewTransform, MillimetresAt96Dpi) {
    ViewTransform v(96);
    CHECK_NEAR(v.pixelsPerMm(), 96 / 25.4, 1e-12);
    const Vec2 s = v.toScreen({25.4, 0});
    CHECK_NEAR(s.x, 96, 1e-9);
}

TEST(ViewTransform, RoundTrip) {
    ViewTransform v(144);
    v.setZoom(2.5);
    v.setPan({30, -12});
    const Vec2 doc{12.3, -4.5};
    const Vec2 back = v.toDocument(v.toScreen(doc));
    CHECK_NEAR(back.x, doc.x, 1e-9);
    CHECK_NEAR(back.y, doc.y, 1e-9);
    CHECK_NEAR(v.lengthToDocument(v.lengthToScreen(7)), 7, 1e-9);
}

TEST(ViewTransform, ZoomClamped) {
    ViewTransform v;
    v.setZoom(1000);
    CHECK_NEAR(v.zoom(), ViewTransform::kMaxZoom, 0);
    v.setZoom(0);
    CHECK_NEAR(v.zoom(), ViewTransform::kMinZoom, 0);
}

TEST(ViewTransform, ZoomAboutKeepsAnchorFixed) {
    ViewTransform v(120);
    v.setPan({10, 20});
    const Vec2 anchor{200, 150};
    const Vec2 docBefore = v.toDocument(anchor);
    v.zoomAbout(anchor, 3.0);
    CHECK_NEAR(v.zoom(), 3.0, 1e-12);
    const Vec2 screenAfter = v.toScreen(docBefore);
    CHECK_NEAR(screenAfter.x, anchor.x, 1e-9);
    CHECK_NEAR(screenAfter.y, anchor.y, 1e-9);
}

TEST(ViewTransform, PanMovesScreenPoints) {
    ViewTransform v;
    const Vec2 a = v.toScreen({1, 1});
    v.panBy({5, -3});
    const Vec2 b = v.toScreen({1, 1});
    CHECK_NEAR(b.x - a.x, 5, 1e-12);
    CHECK_NEAR(b.y - a.y, -3, 1e-12);
}

TEST(ViewTransform, BadDpiFallsBack) {
    ViewTransform v(0);
    CHECK_NEAR(v.dpi(), 96, 0);
}
