#include "pensketch/touch_gesture.h"

namespace pensketch {

bool TouchGesture::down(std::uint32_t id, Vec2 p, double tMs, bool onTappable) {
    if (fingers_.count(id)) return true;
    if (fingers_.size() >= 2) return false;
    if (fingers_.empty() && onTappable) tap_ = Tap{id, p, tMs};
    else tap_.reset();  // a second finger: this is a pinch, not a tap
    fingers_[id] = p;
    return true;
}

TouchGesture::Output TouchGesture::move(std::uint32_t id, Vec2 p, double tMs) {
    (void)tMs;
    Output out;
    const auto it = fingers_.find(id);
    if (it == fingers_.end()) return out;
    if (tap_ && tap_->id == id) {
        if (distance(p, tap_->start) <= params.slopPx) return out;  // still a tap: hold the view still
        tap_.reset();  // dragged off the label: from here on it pans
    }
    if (fingers_.size() == 1) {
        out.pan = p - it->second;
    } else {
        Vec2 other;
        for (const auto& kv : fingers_)
            if (kv.first != id) other = kv.second;
        const Vec2 oldMid = (it->second + other) * 0.5, newMid = (p + other) * 0.5;
        const double oldD = distance(it->second, other), newD = distance(p, other);
        out.pan = newMid - oldMid;
        if (oldD > 1.0 && newD > 1.0) {
            out.zoom = newD / oldD;
            out.zoomCentre = newMid;
        }
    }
    it->second = p;
    return out;
}

TouchGesture::Output TouchGesture::up(std::uint32_t id, Vec2 p, double tMs) {
    Output out;
    if (!fingers_.count(id)) return out;
    if (tap_ && tap_->id == id) {
        if (distance(p, tap_->start) <= params.slopPx && tMs - tap_->startMs <= params.maxTapMs)
            out.tap = tap_->start;
        tap_.reset();
    }
    fingers_.erase(id);
    return out;
}

void TouchGesture::cancel(std::uint32_t id) {
    fingers_.erase(id);
    if (tap_ && tap_->id == id) tap_.reset();
}

void TouchGesture::reset() {
    fingers_.clear();
    tap_.reset();
}

}  // namespace pensketch
