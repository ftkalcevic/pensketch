#include "pensketch/screen_size.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace pensketch {

namespace {

constexpr std::size_t kEdidBlock = 128;
constexpr std::size_t kDescriptors[] = {54, 72, 90, 108};

// Real screens: a 1080p wall TV is about 1.3 px/mm, a phone about 20.
constexpr double kMinPxPerMm = 1.0;
constexpr double kMaxPxPerMm = 25.0;
// How far the physical shape may differ from the pixel shape (rounding of
// centimetre sizes, bezels counted in, slightly non-square pixels).
constexpr double kAspectTolerance = 0.12;

std::string format(const char* fmt, double a, double b) {
    char buf[160];
    std::snprintf(buf, sizeof buf, fmt, a, b);
    return buf;
}

bool validEdid(const std::uint8_t* e, std::size_t size) {
    if (!e || size < kEdidBlock) return false;
    static const std::uint8_t header[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    if (!std::equal(header, header + 8, e)) return false;
    unsigned sum = 0;
    for (std::size_t i = 0; i < kEdidBlock; ++i) sum += e[i];
    return (sum & 0xFF) == 0;
}

}  // namespace

std::optional<EdidSize> parseEdidSize(const std::uint8_t* e, std::size_t size) {
    if (!validEdid(e, size)) return std::nullopt;

    std::optional<EdidSize> cm;
    if (e[21] > 0 && e[22] > 0) cm = EdidSize{e[21] * 10.0, e[22] * 10.0, false};

    // The first detailed timing descriptor (a non-zero pixel clock) carries the
    // image size in millimetres.
    for (std::size_t d : kDescriptors) {
        if (e[d] == 0 && e[d + 1] == 0) continue;  // a display descriptor, not a timing
        const int w = e[d + 12] | ((e[d + 14] & 0xF0) << 4);
        const int h = e[d + 13] | ((e[d + 14] & 0x0F) << 8);
        if (w <= 0 || h <= 0) break;
        const EdidSize mm{static_cast<double>(w), static_cast<double>(h), true};
        // Some sets put a placeholder here (160 x 90 for "16:9"). When it is far
        // from the centimetre size, the centimetre size is the safer one.
        if (cm) {
            const double rw = mm.widthMm / cm->widthMm, rh = mm.heightMm / cm->heightMm;
            const bool rotated = (mm.widthMm > mm.heightMm) != (cm->widthMm > cm->heightMm);
            const double rw2 = mm.widthMm / cm->heightMm, rh2 = mm.heightMm / cm->widthMm;
            auto near = [](double r) { return r > 0.8 && r < 1.25; };
            const bool agree = rotated ? (near(rw2) && near(rh2)) : (near(rw) && near(rh));
            if (!agree) return cm;
        }
        return mm;
    }
    return cm;
}

namespace {

std::string descriptorText(const std::uint8_t* e, std::size_t d) {
    std::string text;
    for (std::size_t i = d + 5; i < d + 18; ++i) {
        const char c = static_cast<char>(e[i]);
        if (c == '\n' || c == '\0') break;
        text += (c >= 0x20 && c < 0x7F) ? c : '?';
    }
    while (!text.empty() && text.back() == ' ') text.pop_back();
    return text;
}

}  // namespace

std::string edidMonitorName(const std::uint8_t* e, std::size_t size) {
    if (!validEdid(e, size)) return {};
    // The monitor name descriptor (0xFC).
    for (std::size_t d : kDescriptors)
        if (e[d] == 0 && e[d + 1] == 0 && e[d + 3] == 0xFC) return descriptorText(e, d);
    // Laptop panels usually have none, but give maker and model as text (0xFE).
    std::string name;
    for (std::size_t d : kDescriptors) {
        if (e[d] != 0 || e[d + 1] != 0 || e[d + 3] != 0xFE) continue;
        const std::string t = descriptorText(e, d);
        if (t.empty()) continue;
        if (!name.empty()) name += ' ';
        name += t;
    }
    return name;
}

SizeCheck checkPhysicalSize(double widthMm, double heightMm, int widthPx, int heightPx) {
    SizeCheck c;
    if (!(widthMm > 0) || !(heightMm > 0)) {
        c.reason = "no size";
        return c;
    }
    if (widthPx <= 0 || heightPx <= 0) {
        c.reason = "resolution unknown";
        return c;
    }
    // The size may be for the panel's other orientation (a tablet held upright).
    if ((widthPx > heightPx) != (widthMm > heightMm) && widthPx != heightPx && widthMm != heightMm)
        std::swap(widthMm, heightMm);
    const double ppmX = widthPx / widthMm, ppmY = heightPx / heightMm;
    const double shape = ppmX / ppmY;  // 1 when the shapes agree
    if (std::fabs(std::log(shape)) > std::log(1.0 + kAspectTolerance)) {
        c.reason = format("shape %.2f:1 does not match the pixels' %.2f:1", widthMm / heightMm,
                          static_cast<double>(widthPx) / heightPx);
        return c;
    }
    const double ppm = std::sqrt(ppmX * ppmY);
    if (ppm < kMinPxPerMm || ppm > kMaxPxPerMm) {
        c.reason = format("%.2f px/mm is not a real screen (%.0f mm wide)", ppm, widthMm);
        return c;
    }
    c.ok = true;
    c.pxPerMm = ppm;
    c.widthMm = widthMm;
    c.heightMm = heightMm;
    return c;
}

PhysicalSize sizeFromDiagonal(double inches, int widthPx, int heightPx) {
    if (!(inches > 0) || widthPx <= 0 || heightPx <= 0) return {};
    const double diagPx = std::hypot(static_cast<double>(widthPx), static_cast<double>(heightPx));
    const double mmPerPx = inches * 25.4 / diagPx;
    return {widthPx * mmPerPx, heightPx * mmPerPx};
}

PhysicalSize sizeFromPxPerMm(double pxPerMm, int widthPx, int heightPx) {
    if (!(pxPerMm > 0) || widthPx <= 0 || heightPx <= 0) return {};
    return {widthPx / pxPerMm, heightPx / pxPerMm};
}

double diagonalInches(const PhysicalSize& s) { return std::hypot(s.widthMm, s.heightMm) / 25.4; }

std::size_t pickDisplay(const std::vector<DisplayCandidate>& displays) {
    for (std::size_t i = 0; i < displays.size(); ++i)
        if (displays[i].internalPanel) return i;
    for (std::size_t i = 0; i < displays.size(); ++i)
        if (displays[i].hasEdidSize) return i;
    return 0;
}

const char* screenSourceName(ScreenSource s) {
    switch (s) {
        case ScreenSource::Manual: return "manual";
        case ScreenSource::Edid: return "EDID";
        case ScreenSource::RemoteDpi: return "remote session (DPI)";
        case ScreenSource::DpiFallback: return "DPI fallback";
    }
    return "";
}

ScreenMetrics resolveScreen(const ScreenInputs& in) {
    ScreenMetrics m;
    std::string note;
    auto use = [&](const SizeCheck& c, ScreenSource src) {
        m.pxPerMm = c.pxPerMm;
        m.widthMm = c.widthMm;
        m.heightMm = c.heightMm;
        m.source = src;
        m.note = note;
        return m;
    };

    if (in.manual) {
        const SizeCheck c = checkPhysicalSize(in.manual->widthMm, in.manual->heightMm, in.widthPx, in.heightPx);
        if (c.ok) return use(c, ScreenSource::Manual);
        note = "Entered size ignored: " + c.reason + ".";
    }
    if (!in.remoteSession && in.edid) {
        const SizeCheck c = checkPhysicalSize(in.edid->widthMm, in.edid->heightMm, in.widthPx, in.heightPx);
        if (c.ok) return use(c, ScreenSource::Edid);
        if (!note.empty()) note += " ";
        note += format("EDID size %.0f x %.0f mm ignored: ", in.edid->widthMm, in.edid->heightMm) + c.reason + ".";
    }

    const double dpi = in.dpi > 0 ? in.dpi : 96.0;
    m.pxPerMm = dpi / 25.4;
    m.source = in.remoteSession ? ScreenSource::RemoteDpi : ScreenSource::DpiFallback;
    m.widthMm = in.widthPx > 0 ? in.widthPx / m.pxPerMm : 0;
    m.heightMm = in.heightPx > 0 ? in.heightPx / m.pxPerMm : 0;
    m.note = note;
    return m;
}

AppSettings settingsFromJson(const std::string& text) {
    AppSettings s;
    try {
        json::Value root = json::parse(text);
        if (!root.isObject()) return s;
        if (const json::Value* screens = root.find("screens"); screens && screens->isObject()) {
            for (const auto& [key, v] : screens->asObject()) {
                if (!v.isObject()) continue;
                const json::Value* w = v.find("widthMm");
                const json::Value* h = v.find("heightMm");
                if (!w || !h || !w->isNumber() || !h->isNumber()) continue;
                ScreenOverride o;
                o.size = {w->asNumber(), h->asNumber()};
                if (!(o.size.widthMm > 0) || !(o.size.heightMm > 0)) continue;
                if (const json::Value* m = v.find("method"); m && m->isString()) o.method = m->asString();
                if (const json::Value* n = v.find("name"); n && n->isString()) o.name = n->asString();
                s.screens[key] = o;
            }
        }
        json::Object rest;
        for (auto& member : root.asObject())
            if (member.first != "screens") rest.push_back(std::move(member));
        s.rest = json::Value(std::move(rest));
    } catch (const std::exception&) {
        return AppSettings{};
    }
    return s;
}

std::string settingsToJson(const AppSettings& s) {
    json::Value root = s.rest.isObject() ? s.rest : json::Value(json::Object{});
    json::Object screens;
    for (const auto& [key, o] : s.screens) {
        json::Object v;
        v.emplace_back("widthMm", o.size.widthMm);
        v.emplace_back("heightMm", o.size.heightMm);
        if (!o.method.empty()) v.emplace_back("method", o.method);
        if (!o.name.empty()) v.emplace_back("name", o.name);
        screens.emplace_back(key, json::Value(std::move(v)));
    }
    root.set("screens", json::Value(std::move(screens)));
    json::WriteOptions opts;
    opts.indent = 2;
    opts.precision = 8;
    return json::write(root, opts) + "\n";
}

}  // namespace pensketch
