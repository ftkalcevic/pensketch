#include "pensketch/camera3d.h"

#include <algorithm>

namespace pensketch {

namespace {
constexpr double kMaxPitch = kPi / 2 - 1e-6;
}

Vec3 Camera3D::eye() const {
    const Vec3 dir{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
    return target + dir * distance;
}

Vec3 Camera3D::forward() const {
    return -Vec3{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
}

Vec3 Camera3D::right() const { return {-std::sin(yaw), std::cos(yaw), 0}; }

Vec3 Camera3D::up() const { return cross(right(), forward()); }

double Camera3D::focal() const {
    return 0.5 * viewportHeight / std::tan(0.5 * fovDeg * kPi / 180.0);
}

void Camera3D::syncScaleAndDistance(bool fromScale) {
    // The two kinds of view agree at the target: px per mm there.
    if (fromScale) distance = focal() / std::max(scale, 1e-9);
    else scale = focal() / std::max(distance, 1e-9);
}

Camera3D::Projected Camera3D::project(Vec3 p) const {
    const Vec3 e = eye();
    const Vec3 v = p - e;
    const double x = dot(v, right()), y = dot(v, up()), z = dot(v, forward());
    Projected out;
    out.depth = z;
    if (perspective) {
        const double f = focal() / std::max(z, 1e-6);
        out.screen = {centre.x + x * f, centre.y - y * f};
    } else {
        out.screen = {centre.x + x * scale, centre.y - y * scale};
    }
    return out;
}

Ray3 Camera3D::unproject(Vec2 s) const {
    const double sx = s.x - centre.x, sy = s.y - centre.y;
    Ray3 r;
    if (perspective) {
        const double f = focal();
        r.origin = eye();
        r.dir = normalized(forward() + right() * (sx / f) - up() * (sy / f));
    } else {
        r.origin = eye() + right() * (sx / scale) - up() * (sy / scale);
        r.dir = forward();
    }
    return r;
}

Vec3 Camera3D::pointAtTargetDepth(Vec2 s) const {
    const Ray3 r = unproject(s);
    const Vec3 n = forward();
    const double t = dot(target - r.origin, n) / dot(r.dir, n);
    return r.origin + r.dir * t;
}

void Camera3D::orbit(double dxPx, double dyPx) {
    yaw -= dxPx * 0.01;
    pitch = std::clamp(pitch + dyPx * 0.01, -kMaxPitch, kMaxPitch);
}

void Camera3D::pan(double dxPx, double dyPx) {
    // The scene moves with the pointer: the target moves the other way.
    target = target - right() * (dxPx / scale) + up() * (dyPx / scale);
}

void Camera3D::zoomAbout(Vec2 s, double factor) {
    if (!(factor > 0)) return;
    const Vec3 before = pointAtTargetDepth(s);
    scale *= factor;
    syncScaleAndDistance(true);
    const Vec3 after = pointAtTargetDepth(s);
    target = target + (before - after);  // keep the point under the pointer
}

void Camera3D::fit(const Box3& b, double widthPx, double heightPx) {
    viewportHeight = heightPx;
    if (b.empty()) return;
    target = b.centre();
    const double r = std::max(b.radius(), 1.0);
    scale = 0.8 * std::min(widthPx, heightPx) / (2.0 * r);
    syncScaleAndDistance(true);
    distance = std::max(distance, 2.5 * r);  // not inside it
    if (perspective) syncScaleAndDistance(false);
}

void Camera3D::setView(StandardView v) {
    switch (v) {
        case StandardView::Iso:
            yaw = -kPi / 4;
            pitch = std::atan(1.0 / std::sqrt(2.0));
            break;
        case StandardView::Front:
            yaw = -kPi / 2;
            pitch = 0;
            break;
        case StandardView::Top:
            yaw = -kPi / 2;
            pitch = kMaxPitch;
            break;
        case StandardView::Right:
            yaw = 0;
            pitch = 0;
            break;
    }
}

Camera3D blendCameras(const Camera3D& a, const Camera3D& b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    Camera3D c = b;
    c.target = lerp(a.target, b.target, t);
    double dy = std::remainder(b.yaw - a.yaw, 2 * kPi);
    c.yaw = a.yaw + dy * t;
    c.pitch = a.pitch + (b.pitch - a.pitch) * t;
    c.scale = a.scale * std::pow(b.scale / std::max(a.scale, 1e-12), t);
    c.syncScaleAndDistance(true);
    if (t >= 1.0) c = b;
    return c;
}

double easeInOut(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

}  // namespace pensketch
