// Fingers on the page when they are not drawing: one finger pans, two
// fingers pan and pinch-zoom, and a finger put down on something tappable
// (a suggestion label) is a tap if it lifts again without moving far.
// Platform-free: the platform layer feeds finger positions in screen pixels
// and applies what comes back.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>

#include "pensketch/geometry.h"

namespace pensketch {

class TouchGesture {
public:
    struct Params {
        double slopPx = 12.0;      // how far a tap may wander (set to ~3 mm on the glass)
        double maxTapMs = 800.0;   // longer than this is a press, not a tap
    };

    // What the view should do after one finger event.
    struct Output {
        Vec2 pan{0, 0};               // move the view by this, screen pixels
        double zoom = 1.0;            // then zoom by this about zoomCentre
        Vec2 zoomCentre{0, 0};
        std::optional<Vec2> tap;      // a tap on something tappable, where it went down
        bool changed() const { return pan.x != 0 || pan.y != 0 || zoom != 1.0; }
    };

    Params params;

    // A finger goes down. `onTappable`: it landed on something a tap acts on,
    // so it waits to see if it is a tap before panning. A third finger is
    // ignored (returns false); the caller should then not track it.
    bool down(std::uint32_t id, Vec2 p, double tMs, bool onTappable);
    Output move(std::uint32_t id, Vec2 p, double tMs);
    Output up(std::uint32_t id, Vec2 p, double tMs);
    void cancel(std::uint32_t id);  // the finger was lost (capture changed)
    void reset();

    bool tracking(std::uint32_t id) const { return fingers_.count(id) != 0; }
    std::size_t fingers() const { return fingers_.size(); }
    bool tapPending() const { return tap_.has_value(); }

private:
    struct Tap {
        std::uint32_t id;
        Vec2 start;
        double startMs;
    };
    std::map<std::uint32_t, Vec2> fingers_;  // last position of each finger
    std::optional<Tap> tap_;
};

}  // namespace pensketch
