// The drawing interface the core renders through. The platform layer
// implements it (Direct2D on Windows); tests implement it with a recorder.
// All coordinates are screen pixels.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "pensketch/geometry.h"
#include "pensketch/stroke.h"

namespace pensketch {

class Canvas {
public:
    virtual ~Canvas() = default;
    // Fills a closed polygon using the non-zero winding rule.
    virtual void fillPolygon(const std::vector<Vec2>& points, const Color& color) = 0;
    // Draws a circle outline.
    virtual void strokeCircle(Vec2 centre, double radius, const Color& color, double lineWidth) = 0;
    // Draws connected line segments (closed joins the last point to the first).
    virtual void strokePolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                                bool closed) = 0;
    virtual void fillCircle(Vec2 centre, double radius, const Color& color) = 0;
    // A short label (UTF-8) centred on a filled disc: used for constraint symbols.
    virtual void drawLabel(Vec2 centre, double radius, const std::string& text, const Color& textColor,
                           const Color& discColor) = 0;

    // A dashed version of strokePolyline (dash lengths follow the line width).
    // The default draws it solid, so simple canvases still work.
    virtual void strokeDashedPolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                                      bool closed) {
        strokePolyline(points, color, lineWidth, closed);
    }

    // ---- For the ribbon (defaults keep simple test canvases working) ----
    enum class Font : std::uint8_t { Ui, Icons };
    virtual void fillRect(const Rect& r, const Color& color) {
        fillPolygon({{r.minX, r.minY}, {r.maxX, r.minY}, {r.maxX, r.maxY}, {r.minX, r.maxY}}, color);
    }
    virtual void fillRoundedRect(const Rect& r, double /*radius*/, const Color& color) { fillRect(r, color); }
    // Text (UTF-8) centred in a box, in the UI font or the icon font.
    virtual void drawText(const Rect& /*box*/, const std::string& /*text*/, double /*sizePx*/,
                          const Color& /*color*/, Font /*font*/) {}
    // Sketch text: left-aligned from the top-left of the box, not clipped.
    virtual void drawTextLeft(const Rect& box, const std::string& text, double sizePx, const Color& color,
                              const std::string& /*font*/ = {}, bool /*bold*/ = false, bool /*italic*/ = false) {
        drawText(box, text, sizePx, color, Font::Ui);
    }
};

}  // namespace pensketch
