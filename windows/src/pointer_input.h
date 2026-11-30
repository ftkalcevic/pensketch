// Win32 pointer and mouse messages -> device-neutral pensketch::PenEvent.
// This is the only place that knows about WM_POINTER*, POINTER_PEN_INFO, etc.
#pragma once

#include <windows.h>

#include <functional>
#include <vector>

#include "pensketch/pen_event.h"

namespace pensketch::win {

// Client pixels to sketch mm: the app casts the ray onto the sketch's plane.
using ScreenToSketch = std::function<Vec2(Vec2)>;

class PointerInput {
public:
    explicit PointerInput(HWND hwnd);

    // Handles WM_POINTER* messages. Appends events (sketch mm, through toSketch) to
    // `out` and returns true if the message was consumed. `samples` receives
    // how many hardware samples the message carried (for the rate readout).
    bool translatePointer(UINT msg, WPARAM wp, LPARAM lp, const ScreenToSketch& toSketch,
                          std::vector<PenEvent>& out, int& samples);

    // Handles mouse messages, so the app also works without a pen. Shift held
    // makes the mouse an eraser. Returns true if consumed.
    bool translateMouse(UINT msg, WPARAM wp, LPARAM lp, const ScreenToSketch& toSketch,
                        std::vector<PenEvent>& out);

    // Current time on the same clock as event timestamps, in ms.
    double nowMs() const;

private:
    double qpcToMs(LONGLONG count) const;
    Vec2 clientPosition(const POINTER_INFO& info) const;
    PenEvent fromPen(const POINTER_PEN_INFO& p, PenAction action, const ScreenToSketch& toSketch) const;
    PenEvent fromTouch(const POINTER_INFO& p, PenAction action, const ScreenToSketch& toSketch) const;

    HWND hwnd_;
    double msPerCount_ = 0.0;
    bool mouseDown_ = false;
};

}  // namespace pensketch::win
