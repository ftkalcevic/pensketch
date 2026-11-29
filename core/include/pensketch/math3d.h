// 3D maths for the 3D view and solids: vectors, rotations (quaternions) and
// 4x4 matrices. Portable: no platform headers. World units are mm, Z up.
#pragma once

#include <array>
#include <cmath>

namespace pensketch {

struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;

    constexpr Vec3() = default;
    constexpr Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    constexpr Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(Vec3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    constexpr bool operator==(Vec3 o) const { return x == o.x && y == o.y && z == o.z; }
    constexpr bool operator!=(Vec3 o) const { return !(*this == o); }
};

inline double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline double distance(Vec3 a, Vec3 b) { return length(a - b); }
inline Vec3 normalized(Vec3 v) {
    const double l = length(v);
    return l > 1e-12 ? v / l : Vec3{};
}
inline Vec3 lerp(Vec3 a, Vec3 b, double t) { return a + (b - a) * t; }
// A unit vector square to v (any one).
Vec3 anyPerpendicular(Vec3 v);

// A rotation.
struct Quat {
    double w = 1.0, x = 0.0, y = 0.0, z = 0.0;
    static Quat axisAngle(Vec3 axis, double radians);
    Quat operator*(const Quat& o) const;  // this after o
    Vec3 rotate(Vec3 v) const;
    Quat conjugate() const { return {w, -x, -y, -z}; }
};

// Row-major 4x4: m[row][col]; points are columns (p' = M p).
struct Mat4 {
    std::array<std::array<double, 4>, 4> m{};
    static Mat4 identity();
    static Mat4 translation(Vec3 t);
    static Mat4 rotation(const Quat& q);
    static Mat4 scale(double s);
    Mat4 operator*(const Mat4& o) const;
    Vec3 transformPoint(Vec3 p) const;   // w taken as 1 (affine)
    Vec3 transformVector(Vec3 v) const;  // no translation
    Mat4 inverseAffine() const;          // for rotations, translations and uniform scale
};

// Axis-aligned bounds.
struct Box3 {
    Vec3 min{1e300, 1e300, 1e300};
    Vec3 max{-1e300, -1e300, -1e300};
    bool empty() const { return min.x > max.x; }
    void add(Vec3 p);
    Vec3 centre() const { return (min + max) * 0.5; }
    double radius() const { return empty() ? 0.0 : 0.5 * distance(min, max); }
};

}  // namespace pensketch
