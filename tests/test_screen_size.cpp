// Screen size on the glass: EDID parsing, the sanity check, and which source wins.
#include <cmath>
#include <cstdint>
#include <vector>

#include "pensketch/screen_size.h"
#include "testing.h"

using namespace pensketch;

namespace {

// Real EDID base blocks read from two monitors.
const std::vector<std::uint8_t> kBenqPd3200u = {
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x09, 0xD1, 0x25, 0x80, 0x45, 0x54, 0x00, 0x00, 0x25, 0x1F, 0x01,
    0x04, 0xB5, 0x46, 0x28, 0x78, 0x3E, 0x87, 0xD1, 0xA8, 0x55, 0x4D, 0x9F, 0x25, 0x0E, 0x50, 0x54, 0xA5, 0x6B, 0x80,
    0x81, 0x80, 0x81, 0xC0, 0x81, 0x00, 0xA9, 0xC0, 0xB3, 0x00, 0xD1, 0xC0, 0x01, 0x01, 0x01, 0x01, 0x4D, 0xD0, 0x00,
    0xA0, 0xF0, 0x70, 0x3E, 0x80, 0x30, 0x20, 0x35, 0x00, 0xC4, 0x8F, 0x21, 0x00, 0x00, 0x1A, 0x00, 0x00, 0x00, 0xFF,
    0x00, 0x46, 0x39, 0x4D, 0x30, 0x30, 0x36, 0x35, 0x35, 0x30, 0x31, 0x39, 0x0A, 0x20, 0x00, 0x00, 0x00, 0xFD, 0x00,
    0x32, 0x4C, 0x1E, 0x8C, 0x3C, 0x00, 0x0A, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x00, 0xFC, 0x00, 0x42,
    0x65, 0x6E, 0x51, 0x20, 0x50, 0x44, 0x33, 0x32, 0x30, 0x30, 0x55, 0x0A, 0x01, 0xCD};

const std::vector<std::uint8_t> kDellP2217h = {
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x10, 0xAC, 0xD9, 0xA0, 0x4C, 0x38, 0x4A, 0x30, 0x25, 0x1A, 0x01,
    0x03, 0x80, 0x30, 0x1B, 0x78, 0xEA, 0xC7, 0xB5, 0xA7, 0x56, 0x53, 0x9C, 0x27, 0x10, 0x50, 0x54, 0xA5, 0x4B, 0x00,
    0x71, 0x4F, 0x81, 0x80, 0xA9, 0xC0, 0xD1, 0xC0, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x3A, 0x80,
    0x18, 0x71, 0x38, 0x2D, 0x40, 0x58, 0x2C, 0x45, 0x00, 0xDC, 0x0B, 0x11, 0x00, 0x00, 0x1E, 0x00, 0x00, 0x00, 0xFF,
    0x00, 0x35, 0x4B, 0x4E, 0x36, 0x58, 0x36, 0x39, 0x41, 0x30, 0x4A, 0x38, 0x4C, 0x0A, 0x00, 0x00, 0x00, 0xFC, 0x00,
    0x44, 0x45, 0x4C, 0x4C, 0x20, 0x50, 0x32, 0x32, 0x31, 0x37, 0x48, 0x0A, 0x20, 0x00, 0x00, 0x00, 0xFD, 0x00, 0x38,
    0x4C, 0x1E, 0x53, 0x11, 0x00, 0x0A, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x01, 0xF8};

// Re-seals the checksum after a test changes bytes.
void fixChecksum(std::vector<std::uint8_t>& e) {
    unsigned sum = 0;
    for (int i = 0; i < 127; ++i) sum += e[static_cast<std::size_t>(i)];
    e[127] = static_cast<std::uint8_t>((256 - (sum & 0xFF)) & 0xFF);
}

// Sets the first detailed timing descriptor's size in mm.
void setTimingSize(std::vector<std::uint8_t>& e, int w, int h) {
    e[66] = static_cast<std::uint8_t>(w & 0xFF);
    e[67] = static_cast<std::uint8_t>(h & 0xFF);
    e[68] = static_cast<std::uint8_t>(((w >> 4) & 0xF0) | ((h >> 8) & 0x0F));
    fixChecksum(e);
}

}  // namespace

TEST(ScreenSize, ParsesTheDetailedTimingSize) {
    const auto benq = parseEdidSize(kBenqPd3200u.data(), kBenqPd3200u.size());
    CHECK(benq.has_value());
    CHECK_NEAR(benq->widthMm, 708.0, 1e-9);  // bytes 66-68, not the 70 x 40 cm of bytes 21-22
    CHECK_NEAR(benq->heightMm, 399.0, 1e-9);
    CHECK(benq->fromDetailedTiming);

    const auto dell = parseEdidSize(kDellP2217h.data(), kDellP2217h.size());
    CHECK(dell.has_value());
    CHECK_NEAR(dell->widthMm, 476.0, 1e-9);
    CHECK_NEAR(dell->heightMm, 267.0, 1e-9);
}

TEST(ScreenSize, ReadsTheMonitorName) {
    CHECK_EQ(edidMonitorName(kBenqPd3200u.data(), kBenqPd3200u.size()), std::string("BenQ PD3200U"));
    CHECK_EQ(edidMonitorName(kDellP2217h.data(), kDellP2217h.size()), std::string("DELL P2217H"));
}

TEST(ScreenSize, LaptopPanelNameFromTextDescriptors) {
    // A laptop panel: no name descriptor, maker and model as 0xFE text instead.
    auto e = kDellP2217h;
    const std::uint8_t maker[13] = {'A', 'U', 'O', '\n', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
    const std::uint8_t model[13] = {'B', '1', '3', '5', 'U', 'A', 'N', '0', '1', '.', '0', '\n', ' '};
    e[93] = 0xFE;  // the 0xFC name descriptor at 90 becomes text
    for (int i = 0; i < 13; ++i) e[static_cast<std::size_t>(95 + i)] = maker[i];
    e[75] = 0xFE;  // so does the 0xFF serial number descriptor at 72
    for (int i = 0; i < 13; ++i) e[static_cast<std::size_t>(77 + i)] = model[i];
    fixChecksum(e);
    CHECK_EQ(edidMonitorName(e.data(), e.size()), std::string("B135UAN01.0 AUO"));
}

TEST(ScreenSize, RejectsBlocksThatAreNotEdids) {
    auto e = kBenqPd3200u;
    e[100] ^= 0x01;  // checksum no longer adds up
    CHECK(!parseEdidSize(e.data(), e.size()));
    CHECK(!parseEdidSize(kBenqPd3200u.data(), 100));  // too short
    auto h = kBenqPd3200u;
    h[0] = 0x01;  // bad header
    fixChecksum(h);
    CHECK(!parseEdidSize(h.data(), h.size()));
    CHECK(!parseEdidSize(nullptr, 128));
}

TEST(ScreenSize, FallsBackToCentimetresAndToNothing) {
    auto e = kDellP2217h;
    setTimingSize(e, 0, 0);
    auto s = parseEdidSize(e.data(), e.size());
    CHECK(s.has_value());
    CHECK(!s->fromDetailedTiming);
    CHECK_NEAR(s->widthMm, 480.0, 1e-9);  // 0x30 = 48 cm
    CHECK_NEAR(s->heightMm, 270.0, 1e-9);

    e[21] = 0;  // a projector: no size at all
    e[22] = 0;
    fixChecksum(e);
    CHECK(!parseEdidSize(e.data(), e.size()));
}

TEST(ScreenSize, PlaceholderTimingSizeLosesToCentimetres) {
    auto e = kBenqPd3200u;
    setTimingSize(e, 160, 90);  // "16:9", not a size
    const auto s = parseEdidSize(e.data(), e.size());
    CHECK(s.has_value());
    CHECK(!s->fromDetailedTiming);
    CHECK_NEAR(s->widthMm, 700.0, 1e-9);
}

TEST(ScreenSize, SanityCheckAcceptsRealScreens) {
    const SizeCheck c = checkPhysicalSize(708, 399, 3840, 2160);
    CHECK(c.ok);
    CHECK_NEAR(c.pxPerMm, std::sqrt((3840.0 / 708) * (2160.0 / 399)), 1e-9);
    // A monitor turned to portrait: the EDID gives the landscape size.
    const SizeCheck p = checkPhysicalSize(476, 267, 1080, 1920);
    CHECK(p.ok);
    CHECK_NEAR(p.widthMm, 267.0, 1e-9);
    CHECK_NEAR(p.heightMm, 476.0, 1e-9);
    // A laptop at 2560 x 1600 with the size rounded to centimetres.
    CHECK(checkPhysicalSize(300, 190, 2560, 1600).ok);
}

TEST(ScreenSize, SanityCheckRejectsNonsense) {
    CHECK(!checkPhysicalSize(0, 0, 1920, 1080).ok);
    CHECK(!checkPhysicalSize(700, 400, 0, 0).ok);
    CHECK(!checkPhysicalSize(400, 400, 1920, 1080).ok);    // wrong shape
    CHECK(!checkPhysicalSize(16, 9, 1920, 1080).ok);       // 120 px/mm
    CHECK(!checkPhysicalSize(16000, 9000, 1920, 1080).ok); // 0.12 px/mm
    CHECK(!checkPhysicalSize(16000, 9000, 1920, 1080).reason.empty());
}

TEST(ScreenSize, SizesTheUserCanEnter) {
    const PhysicalSize d = sizeFromDiagonal(13.3, 1920, 1080);
    CHECK_NEAR(diagonalInches(d), 13.3, 1e-9);
    CHECK_NEAR(d.widthMm / d.heightMm, 1920.0 / 1080.0, 1e-9);
    CHECK_NEAR(d.widthMm, 294.5, 0.1);

    // A credit card measured as 470 px wide.
    const PhysicalSize c = sizeFromPxPerMm(470 / kCreditCardWidthMm, 2560, 1600);
    CHECK_NEAR(c.widthMm, 2560 * kCreditCardWidthMm / 470, 1e-9);
    CHECK_NEAR(c.heightMm, 1600 * kCreditCardWidthMm / 470, 1e-9);

    CHECK_EQ(sizeFromDiagonal(0, 1920, 1080).widthMm, 0.0);
    CHECK_EQ(sizeFromPxPerMm(5, 0, 1080).widthMm, 0.0);
}

TEST(ScreenSize, DuplicatedDisplaysPreferTheLaptopPanel) {
    // A laptop mirrored to a 32" monitor: the external one is listed first.
    CHECK_EQ(pickDisplay({{false, true}, {true, true}}), static_cast<std::size_t>(1));
    // Even when the panel gives no size: the monitor's size would be wrong for it.
    CHECK_EQ(pickDisplay({{false, true}, {true, false}}), static_cast<std::size_t>(1));
    // No panel: the first that has a size.
    CHECK_EQ(pickDisplay({{false, false}, {false, true}}), static_cast<std::size_t>(1));
    CHECK_EQ(pickDisplay({{false, true}}), static_cast<std::size_t>(0));
    CHECK_EQ(pickDisplay({}), static_cast<std::size_t>(0));
}

TEST(ScreenSize, EdidBeatsDpi) {
    ScreenInputs in;
    in.widthPx = 3840;
    in.heightPx = 2160;
    in.dpi = 144;
    in.edid = EdidSize{708, 399, true};
    const ScreenMetrics m = resolveScreen(in);
    CHECK_EQ(m.source, ScreenSource::Edid);
    CHECK_NEAR(m.widthMm, 708.0, 1e-9);
    CHECK_NEAR(m.pxPerMm, 5.42, 0.01);
}

TEST(ScreenSize, ManualBeatsEdid) {
    ScreenInputs in;
    in.widthPx = 2560;
    in.heightPx = 1600;
    in.edid = EdidSize{708, 399, true};
    in.manual = PhysicalSize{301, 188};
    const ScreenMetrics m = resolveScreen(in);
    CHECK_EQ(m.source, ScreenSource::Manual);
    CHECK_NEAR(m.widthMm, 301.0, 1e-9);
}

TEST(ScreenSize, RemoteSessionIgnoresLocalEdids) {
    ScreenInputs in;
    in.widthPx = 2560;
    in.heightPx = 1600;
    in.dpi = 192;  // what the client asked for
    in.remoteSession = true;
    in.edid = EdidSize{708, 399, true};  // this PC's monitor, not the glass being looked at
    const ScreenMetrics m = resolveScreen(in);
    CHECK_EQ(m.source, ScreenSource::RemoteDpi);
    CHECK_NEAR(m.pxPerMm, 192 / 25.4, 1e-9);
    CHECK_NEAR(m.widthMm, 2560 / (192 / 25.4), 1e-9);

    // A size entered for remote sessions still wins.
    in.manual = PhysicalSize{300, 187.5};
    CHECK_EQ(resolveScreen(in).source, ScreenSource::Manual);
}

TEST(ScreenSize, BadSizesFallThroughWithANote) {
    ScreenInputs in;
    in.widthPx = 1920;
    in.heightPx = 1080;
    in.dpi = 120;
    in.edid = EdidSize{160, 900, true};  // wrong shape
    in.manual = PhysicalSize{5, 3};       // typed in cm by mistake
    const ScreenMetrics m = resolveScreen(in);
    CHECK_EQ(m.source, ScreenSource::DpiFallback);
    CHECK_NEAR(m.pxPerMm, 120 / 25.4, 1e-9);
    CHECK(m.note.find("Entered size ignored") != std::string::npos);
    CHECK(m.note.find("EDID size 160 x 900 mm ignored") != std::string::npos);

    ScreenInputs none;  // nothing known at all
    const ScreenMetrics d = resolveScreen(none);
    CHECK_EQ(d.source, ScreenSource::DpiFallback);
    CHECK_NEAR(d.pxPerMm, 96 / 25.4, 1e-9);
}

TEST(ScreenSize, SettingsRoundTripAndKeepOtherMembers) {
    AppSettings s = settingsFromJson(R"({"theme": "dark", "screens": {
        "DISPLAY\\BNQ8025\\5&7e85f2f&4&UID413953": {"widthMm": 708, "heightMm": 399, "method": "size", "name": "BenQ PD3200U"},
        "bad": {"widthMm": -1, "heightMm": 2},
        "alsoBad": 7}})");
    CHECK_EQ(s.screens.size(), static_cast<std::size_t>(1));
    const auto& o = s.screens.at("DISPLAY\\BNQ8025\\5&7e85f2f&4&UID413953");
    CHECK_NEAR(o.size.widthMm, 708.0, 1e-9);
    CHECK_EQ(o.method, std::string("size"));
    CHECK_EQ(o.name, std::string("BenQ PD3200U"));

    s.screens[kRemoteSessionKey] = ScreenOverride{{300.5, 187.8125}, "card", ""};
    const AppSettings back = settingsFromJson(settingsToJson(s));
    CHECK_EQ(back.screens.size(), static_cast<std::size_t>(2));
    CHECK_NEAR(back.screens.at(kRemoteSessionKey).size.heightMm, 187.8125, 1e-9);
    CHECK_EQ(back.screens.at(kRemoteSessionKey).method, std::string("card"));
    const json::Value* theme = back.rest.find("theme");
    CHECK(theme && theme->isString() && theme->asString() == "dark");
}

TEST(ScreenSize, BrokenSettingsGiveDefaults) {
    CHECK(settingsFromJson("").screens.empty());
    CHECK(settingsFromJson("{not json").screens.empty());
    CHECK(settingsFromJson("[1,2]").screens.empty());
    CHECK(settingsFromJson(settingsToJson(AppSettings{})).screens.empty());
}
