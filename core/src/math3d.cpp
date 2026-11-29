#include "pensketch/math3d.h"

#include <algorithm>

namespace pensketch {

Vec3 anyPerpendicular(Vec3 v) {
    const Vec3 a = std::fabs(v.x) < 0.9 * length(v) ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    return normalized(cross(v, a));
}

Quat Quat::axisAngle(Vec3 axis, double radians) {
    const Vec3 u = normalized(axis);
    const double s = std::sin(radians * 0.5);
    return {std::cos(radians * 0.5), u.x * s, u.y * s, u.z * s};
}

Quat Quat::operator*(const Quat& o) const {
    return {w * o.w - x * o.x - y * o.y - z * o.z, w * o.x + x * o.w + y * o.z - z * o.y,
            w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w};
}

Vec3 Quat::rotate(Vec3 v) const {
    const Quat p{0, v.x, v.y, v.z};
    const Quat r = (*this) * p * conjugate();
    return {r.x, r.y, r.z};
}

Mat4 Mat4::identity() {
    Mat4 r;
    for (int i = 0; i < 4; ++i) r.m[i][i] = 1.0;
    return r;
}

Mat4 Mat4::translation(Vec3 t) {
    Mat4 r = identity();
    r.m[0][3] = t.x;
    r.m[1][3] = t.y;
    r.m[2][3] = t.z;
    return r;
}

Mat4 Mat4::rotation(const Quat& q) {
    Mat4 r = identity();
    const Vec3 cx = q.rotate({1, 0, 0}), cy = q.rotate({0, 1, 0}), cz = q.rotate({0, 0, 1});
    r.m[0][0] = cx.x; r.m[1][0] = cx.y; r.m[2][0] = cx.z;
    r.m[0][1] = cy.x; r.m[1][1] = cy.y; r.m[2][1] = cy.z;
    r.m[0][2] = cz.x; r.m[1][2] = cz.y; r.m[2][2] = cz.z;
    return r;
}

Mat4 Mat4::scale(double s) {
    Mat4 r = identity();
    r.m[0][0] = r.m[1][1] = r.m[2][2] = s;
    return r;
}

Mat4 Mat4::operator*(const Mat4& o) const {
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            double s = 0;
            for (int k = 0; k < 4; ++k) s += m[i][k] * o.m[k][j];
            r.m[i][j] = s;
        }
    return r;
}

Vec3 Mat4::transformPoint(Vec3 p) const {
    return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
            m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
            m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]};
}

Vec3 Mat4::transformVector(Vec3 v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

Mat4 Mat4::inverseAffine() const {
    // The 3x3 part is a rotation times a uniform scale: its inverse is the
    // transpose divided by the scale squared.
    const double s2 = m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0];
    Mat4 r = identity();
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = m[j][i] / s2;
    const Vec3 t{m[0][3], m[1][3], m[2][3]};
    const Vec3 ti = r.transformVector(t);
    r.m[0][3] = -ti.x;
    r.m[1][3] = -ti.y;
    r.m[2][3] = -ti.z;
    return r;
}

void Box3::add(Vec3 p) {
    min = {std::min(min.x, p.x), std::min(min.y, p.y), std::min(min.z, p.z)};
    max = {std::max(max.x, p.x), std::max(max.y, p.y), std::max(max.z, p.z)};
}

}  // namespace pensketch
