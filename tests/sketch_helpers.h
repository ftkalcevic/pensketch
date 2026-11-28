// Builds synthetic pen strokes for tests: straight runs, arcs and circles,
// with optional deterministic hand wobble.
#pragma once

#include <cmath>
#include <algorithm>
#include <cstdint>
#include <vector>

#include "pensketch/stroke.h"

namespace testhelp {

using pensketch::Stroke;
using pensketch::StrokePoint;
using pensketch::Vec2;

// Small deterministic pseudo-random wobble in [-amp, amp].
class Wobble {
public:
    explicit Wobble(double amp, std::uint32_t seed = 12345) : amp_(amp), s_(seed) {}
    double next() {
        s_ = s_ * 1664525u + 1013904223u;
        return amp_ * ((s_ >> 8) / 8388608.0 - 1.0);
    }

private:
    double amp_;
    std::uint32_t s_;
};

class PathBuilder {
public:
    explicit PathBuilder(Vec2 start, double wobble = 0.0, double stepMm = 0.5)
        : cur_(start), wobble_(wobble), step_(stepMm) {
        push(start);
    }
    PathBuilder& lineTo(Vec2 p) {
        const double len = pensketch::distance(cur_, p);
        const int n = std::max(1, static_cast<int>(len / step_));
        for (int i = 1; i <= n; ++i) push(pensketch::lerp(cur_, p, static_cast<double>(i) / n));
        cur_ = p;
        return *this;
    }
    // Arc about centre, sweeping `sweepDeg` (positive = increasing atan2 angle).
    PathBuilder& arc(Vec2 centre, double sweepDeg) {
        const double r = pensketch::distance(cur_, centre);
        const double a0 = std::atan2(cur_.y - centre.y, cur_.x - centre.x);
        const double sw = sweepDeg * pensketch::kPi / 180.0;
        const int n = std::max(4, static_cast<int>(std::fabs(sw) * r / step_));
        for (int i = 1; i <= n; ++i) {
            const double a = a0 + sw * i / n;
            push(centre + Vec2{std::cos(a), std::sin(a)} * r);
        }
        cur_ = centre + Vec2{std::cos(a0 + sw), std::sin(a0 + sw)} * r;
        return *this;
    }
    Stroke stroke() const {
        Stroke s;
        s.points = pts_;
        return s;
    }

private:
    void push(Vec2 p) {
        StrokePoint sp;
        sp.pos = p + Vec2{wobble_.next(), wobble_.next()};
        sp.timeMs = 4.0 * static_cast<double>(pts_.size());
        sp.pressure = 0.6;
        pts_.push_back(sp);
    }

    Vec2 cur_;
    Wobble wobble_;
    double step_;
    std::vector<StrokePoint> pts_;
};

inline Stroke circleStroke(Vec2 c, double r, double wobble = 0.0, double sweepDeg = 360.0) {
    return PathBuilder(c + Vec2{r, 0}, wobble).arc(c, sweepDeg).stroke();
}

}  // namespace testhelp
