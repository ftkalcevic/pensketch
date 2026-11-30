#include "pensketch/plane.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

namespace {
constexpr double kMaxPitch = kPi / 2 - 1e-6;  // as the camera's
}

Plane Plane::make(PlaneId id, std::string name, Vec3 origin, Vec3 normal, Vec3 xHint) {
    Plane p;
    p.id = id;
    p.name = std::move(name);
    p.origin = origin;
    p.normal = normalized(normal);
    if (length(p.normal) < 0.5) p.normal = {0, 0, 1};
    Vec3 x = xHint - p.normal * dot(xHint, p.normal);
    if (length(x) < 1e-9) x = anyPerpendicular(p.normal);
    p.xAxis = normalized(x);
    return p;
}

Plane Plane::facing(const Camera3D& cam, PlaneId id, std::string name) {
    return make(id, std::move(name), cam.target, -cam.forward(), cam.right());
}

Vec2 Plane::fromWorld(Vec3 world) const {
    const Vec3 d = world - origin;
    return {dot(d, xAxis), dot(d, yAxis())};
}

std::optional<double> Plane::intersect(const Ray3& ray) const {
    const double denom = dot(ray.dir, normal);
    if (std::fabs(denom) < 1e-9) return std::nullopt;
    const double t = dot(origin - ray.origin, normal) / denom;
    if (t < 0) return std::nullopt;
    return t;
}

bool Plane::operator==(const Plane& o) const {
    return id == o.id && name == o.name && origin == o.origin && normal == o.normal && xAxis == o.xAxis &&
           attached == o.attached && (!attached || face == o.face);
}

std::vector<Plane> originPlanes() {
    return {
        Plane::make(kPlaneXY, "XY", {0, 0, 0}, {0, 0, 1}, {1, 0, 0}),
        Plane::make(kPlaneXZ, "XZ", {0, 0, 0}, {0, -1, 0}, {1, 0, 0}),
        Plane::make(kPlaneYZ, "YZ", {0, 0, 0}, {1, 0, 0}, {0, 1, 0}),
    };
}

std::optional<Vec2> screenToSketch(const Camera3D& cam, const Plane& plane, Vec2 screenPx) {
    Ray3 ray = cam.unproject(screenPx);
    if (!cam.perspective) {
        // An orthographic ray starts on the eye's plane; the scene may lie
        // either side of it, so take the whole line.
        ray.origin = ray.origin - ray.dir * 1e6;
    }
    const auto t = plane.intersect(ray);
    if (!t) return std::nullopt;
    return plane.worldToSketch(ray.origin + ray.dir * *t);
}

Vec2 sketchToScreen(const Camera3D& cam, const Plane& plane, Vec2 sketchMm) {
    return cam.project(plane.sketchToWorld(sketchMm)).screen;
}

Camera3D lookingAt(const Camera3D& from, const Plane& plane, Vec3 target) {
    Camera3D c = from;
    const Vec3 n = plane.normal;
    c.pitch = std::clamp(std::asin(std::clamp(n.z, -1.0, 1.0)), -kMaxPitch, kMaxPitch);
    if (std::hypot(n.x, n.y) > 1e-6) {
        c.yaw = std::atan2(n.y, n.x);
    } else {
        // Looking straight up or down: turn so the camera's right is the plane's X.
        c.yaw = std::atan2(-plane.xAxis.x, plane.xAxis.y);
    }
    c.target = target;
    return c;
}

bool facesPlane(const Camera3D& cam, const Plane& plane, double tolDeg) {
    const double c = std::cos(tolDeg * kPi / 180.0);
    return dot(-cam.forward(), plane.normal) >= c && dot(cam.right(), plane.xAxis) >= c;
}

}  // namespace pensketch
