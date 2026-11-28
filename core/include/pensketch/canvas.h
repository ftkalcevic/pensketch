// The drawing interface the core renders through. The platform layer
// implements it (Direct2D on Windows); tests implement it with a recorder.
// All coordinates are screen pixels.
#pragma once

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
};

}  // namespace pensketch
