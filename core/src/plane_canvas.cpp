#include "pensketch/plane_canvas.h"

#include <cmath>

namespace pensketch {

ViewTransform sketchView(const Camera3D& cam, const Plane& plane, double dpi) {
    ViewTransform v(dpi);
    const auto o = cam.project(plane.sketchToWorld({0, 0}));
    double pxPerMm = cam.scale;
    if (cam.perspective && o.depth > 1e-6) pxPerMm = cam.scale * cam.distance / o.depth;
    v.setZoom(pxPerMm / (dpi / 25.4));
    v.setPan(o.screen);
    return v;
}

Color PlaneCanvas::c(const Color& in) const {
    if (fade_ <= 0.f) return in;
    Color o;
    o.r = in.r + (fadeTo_.r - in.r) * fade_;
    o.g = in.g + (fadeTo_.g - in.g) * fade_;
    o.b = in.b + (fadeTo_.b - in.b) * fade_;
    o.a = in.a;
    return o;
}

bool PlaneCanvas::map(Vec2 flatPx, Vec2& screen) const {
    const auto p = cam_.project(plane_.sketchToWorld(flat_.toDocument(flatPx)));
    if (cam_.perspective && p.depth <= 1e-6) return false;
    screen = p.screen;
    return true;
}

bool PlaneCanvas::mapAll(const std::vector<Vec2>& in, std::vector<Vec2>& out) const {
    out.resize(in.size());
    for (std::size_t i = 0; i < in.size(); ++i)
        if (!map(in[i], out[i])) return false;
    return true;
}

Rect PlaneCanvas::mapRect(const Rect& r, bool& ok) const {
    Rect out;
    Vec2 tl;
    ok = !r.empty() && map({r.minX, r.minY}, tl);
    if (!ok) return out;
    out.add(tl);
    out.add({tl.x + r.width(), tl.y + r.height()});
    return out;
}

void PlaneCanvas::fillPolygon(const std::vector<Vec2>& points, const Color& color) {
    std::vector<Vec2> s;
    if (mapAll(points, s)) target_.fillPolygon(s, c(color));
}

void PlaneCanvas::strokeCircle(Vec2 centre, double radius, const Color& color, double lineWidth) {
    Vec2 s;
    if (map(centre, s)) target_.strokeCircle(s, radius, c(color), lineWidth);
}

void PlaneCanvas::strokePolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth, bool closed) {
    std::vector<Vec2> s;
    if (mapAll(points, s)) target_.strokePolyline(s, c(color), lineWidth, closed);
}

void PlaneCanvas::strokeDashedPolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                                       bool closed) {
    std::vector<Vec2> s;
    if (mapAll(points, s)) target_.strokeDashedPolyline(s, c(color), lineWidth, closed);
}

void PlaneCanvas::fillCircle(Vec2 centre, double radius, const Color& color) {
    Vec2 s;
    if (map(centre, s)) target_.fillCircle(s, radius, c(color));
}

void PlaneCanvas::drawLabel(Vec2 centre, double radius, const std::string& text, const Color& textColor,
                            const Color& discColor) {
    Vec2 s;
    if (map(centre, s)) target_.drawLabel(s, radius, text, c(textColor), c(discColor));
}

void PlaneCanvas::fillRect(const Rect& r, const Color& color) {
    // A rectangle on the plane: its four corners.
    fillPolygon({{r.minX, r.minY}, {r.maxX, r.minY}, {r.maxX, r.maxY}, {r.minX, r.maxY}}, color);
}

void PlaneCanvas::fillRoundedRect(const Rect& r, double /*radius*/, const Color& color) { fillRect(r, color); }

void PlaneCanvas::drawText(const Rect& box, const std::string& text, double sizePx, const Color& color, Font font) {
    // Centred text: keep it centred on where the box's centre lands.
    Vec2 mid;
    if (box.empty() || !map({0.5 * (box.minX + box.maxX), 0.5 * (box.minY + box.maxY)}, mid)) return;
    Rect r;
    r.add({mid.x - 0.5 * box.width(), mid.y - 0.5 * box.height()});
    r.add({mid.x + 0.5 * box.width(), mid.y + 0.5 * box.height()});
    target_.drawText(r, text, sizePx, c(color), font);
}

void PlaneCanvas::drawTextLeft(const Rect& box, const std::string& text, double sizePx, const Color& color,
                               const std::string& font, bool bold, bool italic) {
    bool ok = false;
    const Rect r = mapRect(box, ok);
    if (ok) target_.drawTextLeft(r, text, sizePx, c(color), font, bold, italic);
}

}  // namespace pensketch
