// Draws a 2D sketch on its plane in 3D. A Canvas adapter: the 2D renderer
// draws as usual (with a ViewTransform from sketch mm to "flat" pixels), and
// this maps each flat pixel back to sketch mm, onto the plane in world
// space, and through the camera onto the real canvas. Looking straight at
// the plane with sketchView() as the ViewTransform, flat pixels are screen
// pixels, so the 2D tools see the page they always did. Portable.
//
// Marks drawn at a point (dots, rings, labels, text) keep their pixel size
// and move with their point; lines and fills follow the plane exactly.
#pragma once

#include "pensketch/camera3d.h"
#include "pensketch/canvas.h"
#include "pensketch/plane.h"
#include "pensketch/view_transform.h"

namespace pensketch {

// The ViewTransform from sketch mm to screen pixels for a camera looking
// straight at the plane: px per mm from the camera's scale at the plane, the
// sketch origin where the camera puts it. (Exact when facesPlane(); a useful
// pixel scale otherwise.)
ViewTransform sketchView(const Camera3D& cam, const Plane& plane, double dpi);

class PlaneCanvas final : public Canvas {
public:
    PlaneCanvas(Canvas& target, const Camera3D& cam, const Plane& plane, const ViewTransform& flat)
        : target_(target), cam_(cam), plane_(plane), flat_(flat) {}

    // Blends every colour towards `towards` (0 none, 1 all the way): other
    // sketches drawn dimmed while one is edited.
    void setFade(float amount, const Color& towards) {
        fade_ = amount;
        fadeTo_ = towards;
    }

    // Flat pixels to screen pixels (false if behind the eye).
    bool map(Vec2 flatPx, Vec2& screen) const;

    void fillPolygon(const std::vector<Vec2>& points, const Color& color) override;
    void strokeCircle(Vec2 centre, double radius, const Color& color, double lineWidth) override;
    void strokePolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth, bool closed) override;
    void strokeDashedPolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                              bool closed) override;
    void fillCircle(Vec2 centre, double radius, const Color& color) override;
    void drawLabel(Vec2 centre, double radius, const std::string& text, const Color& textColor,
                   const Color& discColor) override;
    void fillRect(const Rect& r, const Color& color) override;
    void fillRoundedRect(const Rect& r, double radius, const Color& color) override;
    void drawText(const Rect& box, const std::string& text, double sizePx, const Color& color, Font font) override;
    void drawTextLeft(const Rect& box, const std::string& text, double sizePx, const Color& color,
                      const std::string& font = {}, bool bold = false, bool italic = false) override;

private:
    Color c(const Color& in) const;
    bool mapAll(const std::vector<Vec2>& in, std::vector<Vec2>& out) const;
    Rect mapRect(const Rect& r, bool& ok) const;  // moved with its corner, size kept

    Canvas& target_;
    const Camera3D& cam_;
    const Plane& plane_;
    ViewTransform flat_;
    float fade_ = 0.f;
    Color fadeTo_{1, 1, 1, 1};
};

}  // namespace pensketch
