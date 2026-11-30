#include "pointer_input.h"

#include <windowsx.h>

#include <cmath>

namespace pensketch::win {

namespace {

// Mouse messages Windows synthesises from pen or touch carry this signature.
bool isFromPenOrTouch() {
    return (static_cast<ULONG_PTR>(GetMessageExtraInfo()) & 0xFFFFFF00u) == 0xFF515700u;
}

}  // namespace

PointerInput::PointerInput(HWND hwnd) : hwnd_(hwnd) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    msPerCount_ = 1000.0 / static_cast<double>(f.QuadPart);
}

double PointerInput::qpcToMs(LONGLONG count) const {
    return static_cast<double>(count) * msPerCount_;
}

double PointerInput::nowMs() const {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return qpcToMs(c.QuadPart);
}

// Sub-pixel client position. ptHimetricLocation has far finer resolution than
// ptPixelLocation; map it through the device and display rectangles. If the
// result disagrees with the pixel location (rotated screens, odd drivers),
// fall back to the pixel location.
Vec2 PointerInput::clientPosition(const POINTER_INFO& info) const {
    POINT origin{0, 0};
    ClientToScreen(hwnd_, &origin);
    const Vec2 pixel{static_cast<double>(info.ptPixelLocation.x - origin.x),
                     static_cast<double>(info.ptPixelLocation.y - origin.y)};

    RECT dev{}, disp{};
    if (!GetPointerDeviceRects(info.sourceDevice, &dev, &disp)) return pixel;
    const double devW = dev.right - dev.left, devH = dev.bottom - dev.top;
    const double dispW = disp.right - disp.left, dispH = disp.bottom - disp.top;
    if (devW <= 0 || devH <= 0 || dispW <= 0 || dispH <= 0) return pixel;

    const Vec2 fine{disp.left + (info.ptHimetricLocation.x - dev.left) * dispW / devW - origin.x,
                    disp.top + (info.ptHimetricLocation.y - dev.top) * dispH / devH - origin.y};
    return distance(fine, pixel) <= 2.0 ? fine : pixel;
}

PenEvent PointerInput::fromPen(const POINTER_PEN_INFO& p, PenAction action,
                               const ScreenToSketch& toSketch) const {
    PenEvent e;
    e.action = action;
    e.kind = PointerKind::Pen;
    e.pointerId = p.pointerInfo.pointerId;
    e.pos = toSketch(clientPosition(p.pointerInfo));
    e.timeMs = p.pointerInfo.PerformanceCount ? qpcToMs(static_cast<LONGLONG>(p.pointerInfo.PerformanceCount))
                                              : nowMs();
    e.hasPressure = (p.penMask & PEN_MASK_PRESSURE) != 0;
    e.pressure = e.hasPressure ? std::fmin(1.0, p.pressure / 1024.0) : 0.5;
    e.hasTilt = (p.penMask & (PEN_MASK_TILT_X | PEN_MASK_TILT_Y)) != 0;
    e.tiltX = (p.penMask & PEN_MASK_TILT_X) ? p.tiltX : 0;
    e.tiltY = (p.penMask & PEN_MASK_TILT_Y) ? p.tiltY : 0;
    e.eraser = (p.penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0;
    e.buttons = (p.penFlags & PEN_FLAG_BARREL) ? kButtonBarrel : kButtonNone;
    return e;
}

PenEvent PointerInput::fromTouch(const POINTER_INFO& p, PenAction action,
                                 const ScreenToSketch& toSketch) const {
    PenEvent e;
    e.action = action;
    e.kind = PointerKind::Touch;
    e.pointerId = p.pointerId;
    e.pos = toSketch(clientPosition(p));
    e.timeMs = p.PerformanceCount ? qpcToMs(static_cast<LONGLONG>(p.PerformanceCount)) : nowMs();
    return e;
}

bool PointerInput::translatePointer(UINT msg, WPARAM wp, LPARAM, const ScreenToSketch& toSketch,
                                    std::vector<PenEvent>& out, int& samples) {
    samples = 0;
    switch (msg) {
        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP:
        case WM_POINTERENTER:
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED:
            break;
        default:
            return false;
    }
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INPUT_TYPE type = PT_POINTER;
    if (!GetPointerType(id, &type)) return false;
    if (type != PT_PEN && type != PT_TOUCH) return false;  // touchpads etc.: default handling

    if (msg == WM_POINTERCAPTURECHANGED) {
        PenEvent e;
        e.action = PenAction::Cancel;
        e.kind = type == PT_PEN ? PointerKind::Pen : PointerKind::Touch;
        e.pointerId = id;
        e.timeMs = nowMs();
        out.push_back(e);
        return true;
    }

    if (type == PT_PEN) {
        POINTER_PEN_INFO info{};
        if (!GetPointerPenInfo(id, &info)) return false;
        switch (msg) {
            case WM_POINTERDOWN:
                // Windows captures the pointer to this window until it lifts.
                out.push_back(fromPen(info, PenAction::Down, toSketch));
                samples = 1;
                break;
            case WM_POINTERUP:
                out.push_back(fromPen(info, PenAction::Up, toSketch));
                samples = 1;
                break;
            case WM_POINTERENTER:
                out.push_back(fromPen(info, PenAction::HoverEnter, toSketch));
                samples = 1;
                break;
            case WM_POINTERLEAVE:
                out.push_back(fromPen(info, PenAction::HoverLeave, toSketch));
                samples = 1;
                break;
            case WM_POINTERUPDATE: {
                // Windows coalesces samples; fetch all of them (newest first).
                UINT32 count = info.pointerInfo.historyCount ? info.pointerInfo.historyCount : 1;
                std::vector<POINTER_PEN_INFO> hist(count);
                if (!GetPointerPenInfoHistory(id, &count, hist.data())) {
                    hist.assign(1, info);
                    count = 1;
                }
                for (UINT32 i = count; i-- > 0;) {
                    const bool contact = (hist[i].pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) != 0;
                    out.push_back(fromPen(hist[i], contact ? PenAction::Move : PenAction::Hover, toSketch));
                }
                samples = static_cast<int>(count);
                break;
            }
        }
        return true;
    }

    // Touch. The core decides whether to use it (palm rejection lives there).
    POINTER_INFO info{};
    if (!GetPointerInfo(id, &info)) return false;
    switch (msg) {
        case WM_POINTERDOWN: out.push_back(fromTouch(info, PenAction::Down, toSketch)); break;
        case WM_POINTERUP: out.push_back(fromTouch(info, PenAction::Up, toSketch)); break;
        case WM_POINTERENTER: out.push_back(fromTouch(info, PenAction::HoverEnter, toSketch)); break;
        case WM_POINTERLEAVE: out.push_back(fromTouch(info, PenAction::HoverLeave, toSketch)); break;
        case WM_POINTERUPDATE: {
            UINT32 count = info.historyCount ? info.historyCount : 1;
            std::vector<POINTER_INFO> hist(count);
            if (!GetPointerInfoHistory(id, &count, hist.data())) {
                hist.assign(1, info);
                count = 1;
            }
            for (UINT32 i = count; i-- > 0;) {
                const bool contact = (hist[i].pointerFlags & POINTER_FLAG_INCONTACT) != 0;
                out.push_back(fromTouch(hist[i], contact ? PenAction::Move : PenAction::Hover, toSketch));
            }
            break;
        }
    }
    samples = 0;  // the rate readout is for the pen only
    return true;
}

bool PointerInput::translateMouse(UINT msg, WPARAM wp, LPARAM lp, const ScreenToSketch& toSketch,
                                  std::vector<PenEvent>& out) {
    PenAction action;
    switch (msg) {
        case WM_LBUTTONDOWN:
            action = PenAction::Down;
            break;
        case WM_MOUSEMOVE:
            action = mouseDown_ ? PenAction::Move : PenAction::Hover;
            break;
        case WM_LBUTTONUP:
            if (!mouseDown_) return false;
            action = PenAction::Up;
            break;
        default:
            return false;
    }
    if (isFromPenOrTouch()) return true;  // already handled as pointer input

    PenEvent e;
    e.action = action;
    e.kind = PointerKind::Mouse;
    e.pointerId = 0;
    e.pos = toSketch({static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp))});
    e.timeMs = nowMs();
    e.pressure = 0.5;
    e.hasPressure = false;
    e.eraser = (wp & MK_SHIFT) != 0;
    out.push_back(e);

    if (action == PenAction::Down) {
        mouseDown_ = true;
        SetCapture(hwnd_);
    } else if (action == PenAction::Up) {
        mouseDown_ = false;
        ReleaseCapture();
    }
    return true;
}

}  // namespace pensketch::win
