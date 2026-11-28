// Basic 2D geometry used throughout the core. Portable: no platform headers.
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace pensketch {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    constexpr Vec2() = default;
    constexpr Vec2(double x_, double y_) : x(x_), y(y_) {}

    constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(double s) const { return {x * s, y * s}; }
    constexpr Vec2 operator/(double s) const { return {x / s, y / s}; }
    Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
    constexpr bool operator==(Vec2 o) const { return x == o.x && y == o.y; }
    constexpr bool operator!=(Vec2 o) const { return !(*this == o); }
};

constexpr double kPi = 3.14159265358979323846;

inline double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline double cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
inline double length(Vec2 v) { return std::sqrt(dot(v, v)); }
inline double distance(Vec2 a, Vec2 b) { return length(a - b); }

// Unit vector in the direction of v, or (0,0) when v is (nearly) zero.
inline Vec2 normalized(Vec2 v) {
    const double len = length(v);
    return len > 1e-12 ? v / len : Vec2{};
}

// Perpendicular, rotated 90 degrees counter-clockwise (in a y-up frame).
inline Vec2 perp(Vec2 v) { return {-v.y, v.x}; }

inline Vec2 lerp(Vec2 a, Vec2 b, double t) { return a + (b - a) * t; }

// Closest point on segment ab to p, and the parameter t in [0,1] along it.
inline Vec2 closestPointOnSegment(Vec2 p, Vec2 a, Vec2 b, double* tOut = nullptr) {
    const Vec2 ab = b - a;
    const double len2 = dot(ab, ab);
    double t = len2 > 0.0 ? dot(p - a, ab) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    if (tOut) *tOut = t;
    return a + ab * t;
}

inline double distancePointSegment(Vec2 p, Vec2 a, Vec2 b) {
    return distance(p, closestPointOnSegment(p, a, b));
}

// True when segments ab and cd cross or touch.
bool segmentsIntersect(Vec2 a, Vec2 b, Vec2 c, Vec2 d);

// Shortest distance between segments ab and cd (0 when they intersect).
double distanceSegmentSegment(Vec2 a, Vec2 b, Vec2 c, Vec2 d);

// Axis-aligned bounding box. Starts empty; grows with add().
struct Rect {
    double minX = std::numeric_limits<double>::infinity();
    double minY = std::numeric_limits<double>::infinity();
    double maxX = -std::numeric_limits<double>::infinity();
    double maxY = -std::numeric_limits<double>::infinity();

    bool empty() const { return minX > maxX || minY > maxY; }
    double width() const { return empty() ? 0.0 : maxX - minX; }
    double height() const { return empty() ? 0.0 : maxY - minY; }

    void add(Vec2 p) {
        minX = std::min(minX, p.x); minY = std::min(minY, p.y);
        maxX = std::max(maxX, p.x); maxY = std::max(maxY, p.y);
    }
    void addRect(const Rect& r) {
        if (r.empty()) return;
        add(Vec2{r.minX, r.minY});
        add(Vec2{r.maxX, r.maxY});
    }
    Rect inflated(double d) const {
        if (empty()) return *this;
        Rect r = *this;
        r.minX -= d; r.minY -= d; r.maxX += d; r.maxY += d;
        return r;
    }
    bool intersects(const Rect& o) const {
        return !empty() && !o.empty() &&
               minX <= o.maxX && o.minX <= maxX &&
               minY <= o.maxY && o.minY <= maxY;
    }
    bool contains(Vec2 p) const {
        return !empty() && p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY;
    }
};

}  // namespace pensketch
