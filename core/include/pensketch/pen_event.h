// Device-neutral pen input. The platform layer (Win32 today, maybe Android
// later) converts its native pointer messages into these events; nothing in
// the core knows where they came from.
#pragma once

#include <cstdint>

#include "pensketch/geometry.h"

namespace pensketch {

enum class PointerKind : std::uint8_t {
    Pen,    // a stylus tip (or its eraser end, see PenEvent::eraser)
    Touch,  // a finger or palm
    Mouse,  // a mouse; treated like a pen with fixed pressure
};

enum class PenAction : std::uint8_t {
    HoverEnter,  // came into range without touching
    Hover,       // moved while in range, not touching
    HoverLeave,  // left range
    Down,        // touched the surface
    Move,        // moved while touching
    Up,          // lifted
    Cancel,      // the platform withdrew the contact (e.g. palm detected)
};

// Button bits for PenEvent::buttons.
enum PenButton : std::uint32_t {
    kButtonNone = 0,
    kButtonBarrel = 1u << 0,  // side / barrel button
};

struct PenEvent {
    PenAction action = PenAction::Move;
    PointerKind kind = PointerKind::Pen;
    std::uint32_t pointerId = 0;  // platform id, to tell simultaneous contacts apart

    Vec2 pos;              // document coordinates, millimetres
    double timeMs = 0.0;   // monotonic time, milliseconds (any origin)
    double pressure = 0.5; // 0..1; platforms without pressure send 0.5
    double tiltX = 0.0;    // degrees, -90..90 (0 = upright)
    double tiltY = 0.0;    // degrees, -90..90
    bool hasPressure = false;
    bool hasTilt = false;

    bool eraser = false;          // eraser end in use, or eraser button held
    std::uint32_t buttons = kButtonNone;
};

}  // namespace pensketch
