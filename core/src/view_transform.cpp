#include "pensketch/view_transform.h"

#include <algorithm>

namespace pensketch {

void ViewTransform::setDpi(double dpi) { dpi_ = dpi > 1.0 ? dpi : 96.0; }

void ViewTransform::setZoom(double zoom) { zoom_ = std::clamp(zoom, kMinZoom, kMaxZoom); }

void ViewTransform::zoomAbout(Vec2 screenPx, double factor) {
    if (factor <= 0.0) return;
    const Vec2 anchor = toDocument(screenPx);
    setZoom(zoom_ * factor);
    // Move the pan so the anchor maps back to the same screen point.
    pan_ = screenPx - anchor * pixelsPerMm();
}

}  // namespace pensketch
