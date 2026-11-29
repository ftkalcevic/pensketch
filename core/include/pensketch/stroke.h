// The stroke model: what the user drew, in document units (mm, ms).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "pensketch/geometry.h"

namespace pensketch {

struct StrokePoint {
    Vec2 pos;              // mm
    double timeMs = 0.0;   // ms since the stroke started
    double pressure = 0.5; // 0..1
    double tiltX = 0.0;    // degrees
    double tiltY = 0.0;    // degrees

    bool operator==(const StrokePoint& o) const {
        return pos == o.pos && timeMs == o.timeMs && pressure == o.pressure &&
               tiltX == o.tiltX && tiltY == o.tiltY;
    }
};

struct Color {
    float r = 0.f, g = 0.f, b = 0.f, a = 1.f;

    bool operator==(const Color& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
    bool operator!=(const Color& o) const { return !(*this == o); }

    // "#rrggbb" or "#rrggbbaa".
    std::string toHex() const;
    // Parses "#rrggbb" or "#rrggbbaa"; returns false (and leaves out alone) on bad input.
    static bool fromHex(const std::string& s, Color& out);
};

struct StrokeStyle {
    double widthMm = 0.6;  // nominal width at full pressure
    Color color{0.12f, 0.12f, 0.14f, 1.f};

    bool operator==(const StrokeStyle& o) const {
        return widthMm == o.widthMm && color == o.color;
    }
};

using StrokeId = std::uint64_t;

struct Stroke {
    StrokeId id = 0;  // 0 = not yet assigned; Document::add assigns one
    StrokeStyle style;
    std::vector<StrokePoint> points;
    bool construction = false;  // drawn for construction: its geometry is construction geometry
    std::uint64_t solid = 0;    // read into this solid by 3D clean up (0: not)

    Rect bounds() const;  // of the centre line (not including width)

    bool operator==(const Stroke& o) const {
        return id == o.id && style == o.style && points == o.points && construction == o.construction &&
               solid == o.solid;
    }
};

}  // namespace pensketch
