#include "pensketch/stroke.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace pensketch {

namespace {
int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int toByte(float v) {
    return static_cast<int>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f));
}
}  // namespace

std::string Color::toHex() const {
    char buf[16];
    if (toByte(a) == 255) {
        std::snprintf(buf, sizeof buf, "#%02x%02x%02x", toByte(r), toByte(g), toByte(b));
    } else {
        std::snprintf(buf, sizeof buf, "#%02x%02x%02x%02x", toByte(r), toByte(g), toByte(b),
                      toByte(a));
    }
    return buf;
}

bool Color::fromHex(const std::string& s, Color& out) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') return false;
    float ch[4] = {0, 0, 0, 1};
    const int n = static_cast<int>((s.size() - 1) / 2);
    for (int i = 0; i < n; ++i) {
        const int hi = hexDigit(s[1 + 2 * i]);
        const int lo = hexDigit(s[2 + 2 * i]);
        if (hi < 0 || lo < 0) return false;
        ch[i] = static_cast<float>(hi * 16 + lo) / 255.f;
    }
    out = Color{ch[0], ch[1], ch[2], ch[3]};
    return true;
}

Rect Stroke::bounds() const {
    Rect r;
    for (const auto& p : points) r.add(p.pos);
    return r;
}

}  // namespace pensketch
