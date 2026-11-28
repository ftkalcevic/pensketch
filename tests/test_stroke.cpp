#include "pensketch/stroke.h"
#include "testing.h"

using namespace pensketch;

TEST(Color, HexRoundTrip) {
    Color c;
    CHECK(Color::fromHex("#ff8000", c));
    CHECK_NEAR(c.r, 1.0, 1e-6);
    CHECK_NEAR(c.g, 128 / 255.0, 1e-6);
    CHECK_NEAR(c.b, 0.0, 1e-6);
    CHECK_NEAR(c.a, 1.0, 1e-6);
    CHECK_EQ(c.toHex(), std::string("#ff8000"));
}

TEST(Color, HexWithAlpha) {
    Color c;
    CHECK(Color::fromHex("#10203080", c));
    CHECK_NEAR(c.a, 128 / 255.0, 1e-6);
    CHECK_EQ(c.toHex(), std::string("#10203080"));
    CHECK(Color::fromHex("#ABCDEF", c));
    CHECK_EQ(c.toHex(), std::string("#abcdef"));
}

TEST(Color, BadHexRejected) {
    Color c{0.5f, 0.5f, 0.5f, 1.f};
    const Color before = c;
    CHECK(!Color::fromHex("ff8000", c));
    CHECK(!Color::fromHex("#ff80", c));
    CHECK(!Color::fromHex("#gg8000", c));
    CHECK(!Color::fromHex("", c));
    CHECK(c == before);
}

TEST(Stroke, Bounds) {
    Stroke s;
    CHECK(s.bounds().empty());
    s.points.push_back({{1, 1}});
    s.points.push_back({{4, -2}});
    const Rect r = s.bounds();
    CHECK_NEAR(r.minX, 1, 0);
    CHECK_NEAR(r.minY, -2, 0);
    CHECK_NEAR(r.maxX, 4, 0);
    CHECK_NEAR(r.maxY, 1, 0);
}
