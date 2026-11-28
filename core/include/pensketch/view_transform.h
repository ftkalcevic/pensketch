// Maps between document millimetres and screen pixels, with zoom and pan.
// Screen y grows downward, and so does document y, so a sketch looks the same
// as it was drawn. (Conversion to a y-up CAD frame happens on export.)
#pragma once

#include "pensketch/geometry.h"

namespace pensketch {

class ViewTransform {
public:
    // dpi: the monitor's pixels per inch (96 at 100% scaling).
    explicit ViewTransform(double dpi = 96.0) { setDpi(dpi); }

    void setDpi(double dpi);
    double dpi() const { return dpi_; }

    // Screen pixels per document millimetre, including zoom.
    double pixelsPerMm() const { return dpi_ / 25.4 * zoom_; }

    double zoom() const { return zoom_; }
    void setZoom(double zoom);  // clamped to [minZoom, maxZoom]
    Vec2 pan() const { return pan_; }
    void setPan(Vec2 panPx) { pan_ = panPx; }
    void panBy(Vec2 deltaPx) { pan_ += deltaPx; }

    // Zooms by factor, keeping the document point under screenPx fixed.
    void zoomAbout(Vec2 screenPx, double factor);

    Vec2 toScreen(Vec2 docMm) const { return docMm * pixelsPerMm() + pan_; }
    Vec2 toDocument(Vec2 screenPx) const { return (screenPx - pan_) / pixelsPerMm(); }
    double lengthToScreen(double mm) const { return mm * pixelsPerMm(); }
    double lengthToDocument(double px) const { return px / pixelsPerMm(); }

    static constexpr double kMinZoom = 0.05;
    static constexpr double kMaxZoom = 50.0;

private:
    double dpi_ = 96.0;
    double zoom_ = 1.0;
    Vec2 pan_;
};

}  // namespace pensketch
