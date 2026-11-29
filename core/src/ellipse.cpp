#include "pensketch/ellipse.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace pensketch {

namespace {

using M3 = std::array<std::array<double, 3>, 3>;
using V3 = std::array<double, 3>;

bool invert3(const M3& m, M3& out) {
    const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
                       m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                       m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (std::fabs(det) < 1e-300) return false;
    out[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det;
    out[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det;
    out[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det;
    out[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) / det;
    out[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det;
    out[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det;
    out[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det;
    out[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det;
    out[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det;
    return true;
}

M3 mul(const M3& a, const M3& b) {
    M3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) r[i][j] += a[i][k] * b[k][j];
    return r;
}

// Real roots of x^3 + p2 x^2 + p1 x + p0.
std::vector<double> cubicRoots(double p2, double p1, double p0) {
    const double a = p2 / 3.0;
    const double q = p1 / 3.0 - a * a;
    const double r = 0.5 * (p1 * a - p0) - a * a * a;
    const double disc = q * q * q + r * r;
    std::vector<double> out;
    if (disc > 0) {
        const double s = std::cbrt(r + std::sqrt(disc));
        const double t = std::cbrt(r - std::sqrt(disc));
        out.push_back(s + t - a);
    } else {
        const double rho = std::sqrt(std::max(-q * q * q, 0.0));
        const double th = std::acos(std::clamp(rho > 0 ? r / rho : 0.0, -1.0, 1.0));
        const double m = 2.0 * std::cbrt(rho);
        for (int k = 0; k < 3; ++k) out.push_back(m * std::cos((th + 2 * kPi * k) / 3.0) - a);
    }
    return out;
}

V3 nullVector(const M3& m) {
    // The cross product of the two rows that give the longest one.
    V3 best{0, 0, 0};
    double bestLen = -1;
    for (int i = 0; i < 3; ++i)
        for (int j = i + 1; j < 3; ++j) {
            const V3 c{m[i][1] * m[j][2] - m[i][2] * m[j][1], m[i][2] * m[j][0] - m[i][0] * m[j][2],
                       m[i][0] * m[j][1] - m[i][1] * m[j][0]};
            const double l = c[0] * c[0] + c[1] * c[1] + c[2] * c[2];
            if (l > bestLen) {
                bestLen = l;
                best = c;
            }
        }
    return best;
}

}  // namespace

Vec2 Ellipse2::majorDir() const { return {std::cos(angle), std::sin(angle)}; }
Vec2 Ellipse2::minorDir() const { return {-std::sin(angle), std::cos(angle)}; }

Vec2 Ellipse2::pointAt(double t) const {
    return centre + majorDir() * (a * std::cos(t)) + minorDir() * (b * std::sin(t));
}

double Ellipse2::parameterOf(Vec2 p) const {
    const Vec2 d = p - centre;
    return std::atan2(dot(d, minorDir()) / std::max(b, 1e-12), dot(d, majorDir()) / std::max(a, 1e-12));
}

double Ellipse2::distanceTo(Vec2 p) const {
    // A coarse search, then a finer one about the best.
    double bestT = parameterOf(p), best = distance(p, pointAt(bestT));
    for (int i = 0; i < 72; ++i) {
        const double t = 2 * kPi * i / 72;
        const double d = distance(p, pointAt(t));
        if (d < best) {
            best = d;
            bestT = t;
        }
    }
    double step = 2 * kPi / 72;
    for (int k = 0; k < 12; ++k) {
        step *= 0.5;
        for (double t : {bestT - step, bestT + step}) {
            const double d = distance(p, pointAt(t));
            if (d < best) {
                best = d;
                bestT = t;
            }
        }
    }
    return best;
}

std::optional<EllipseFit> fitEllipse(const std::vector<Vec2>& pts) {
    if (pts.size() < 6) return std::nullopt;
    // Centre and scale the points, for a well-conditioned fit.
    Vec2 mean{0, 0};
    for (Vec2 p : pts) mean += p;
    mean = mean / static_cast<double>(pts.size());
    double s = 0;
    for (Vec2 p : pts) s += distance(p, mean);
    s /= static_cast<double>(pts.size());
    if (s < 1e-9) return std::nullopt;
    M3 S1{}, S2{}, S3{};
    for (Vec2 q : pts) {
        const Vec2 p = (q - mean) / s;
        const V3 d1{p.x * p.x, p.x * p.y, p.y * p.y};
        const V3 d2{p.x, p.y, 1.0};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) {
                S1[i][j] += d1[i] * d1[j];
                S2[i][j] += d1[i] * d2[j];
                S3[i][j] += d2[i] * d2[j];
            }
    }
    M3 S3i;
    if (!invert3(S3, S3i)) return std::nullopt;
    M3 S2t{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) S2t[i][j] = S2[j][i];
    M3 T = mul(S3i, S2t);
    for (auto& row : T)
        for (double& v : row) v = -v;
    M3 M = mul(S2, T);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) M[i][j] += S1[i][j];
    // Premultiply by the inverse of the constraint matrix C1.
    M3 Mc{};
    for (int j = 0; j < 3; ++j) {
        Mc[0][j] = M[2][j] / 2.0;
        Mc[1][j] = -M[1][j];
        Mc[2][j] = M[0][j] / 2.0;
    }
    // Eigenvalues from the characteristic polynomial.
    const double tr = Mc[0][0] + Mc[1][1] + Mc[2][2];
    const double c1 = Mc[0][0] * Mc[1][1] - Mc[0][1] * Mc[1][0] + Mc[0][0] * Mc[2][2] - Mc[0][2] * Mc[2][0] +
                      Mc[1][1] * Mc[2][2] - Mc[1][2] * Mc[2][1];
    const double det = Mc[0][0] * (Mc[1][1] * Mc[2][2] - Mc[1][2] * Mc[2][1]) -
                       Mc[0][1] * (Mc[1][0] * Mc[2][2] - Mc[1][2] * Mc[2][0]) +
                       Mc[0][2] * (Mc[1][0] * Mc[2][1] - Mc[1][1] * Mc[2][0]);
    V3 a1{0, 0, 0};
    bool found = false;
    for (double lam : cubicRoots(-tr, c1, -det)) {
        M3 A = Mc;
        for (int i = 0; i < 3; ++i) A[i][i] -= lam;
        const V3 v = nullVector(A);
        if (4 * v[0] * v[2] - v[1] * v[1] > 0) {
            a1 = v;
            found = true;
            break;
        }
    }
    if (!found) return std::nullopt;
    V3 a2{0, 0, 0};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) a2[i] += T[i][j] * a1[j];
    const double A = a1[0], B = a1[1], C = a1[2], D = a2[0], E = a2[1], F = a2[2];
    // To centre, axes and angle.
    const double den = 4 * A * C - B * B;
    if (std::fabs(den) < 1e-300) return std::nullopt;
    const double x0 = (B * E - 2 * C * D) / den, y0 = (B * D - 2 * A * E) / den;
    const double F0 = A * x0 * x0 + B * x0 * y0 + C * y0 * y0 + D * x0 + E * y0 + F;
    const double m = 0.5 * (A + C), dd = std::sqrt(std::max(0.0, 0.25 * (A - C) * (A - C) + 0.25 * B * B));
    const double l1 = m - dd, l2 = m + dd;  // l1 <= l2: l1 goes with the major axis
    if (!(-F0 / l1 > 0) || !(-F0 / l2 > 0)) return std::nullopt;
    Ellipse2 e;
    e.a = std::sqrt(-F0 / l1) * s;
    e.b = std::sqrt(-F0 / l2) * s;
    e.centre = Vec2{x0, y0} * s + mean;
    // The major axis is the eigenvector of [[A, B/2], [B/2, C]] for l1.
    {
        // The axes' directions; the major one goes with the smaller eigenvalue.
        const double t0 = 0.5 * std::atan2(B, A - C);
        const double c0 = std::cos(t0), s0 = std::sin(t0);
        const double v0 = A * c0 * c0 + B * c0 * s0 + C * s0 * s0;
        e.angle = std::fabs(v0 - l1) <= std::fabs(v0 - l2) ? t0 : t0 + kPi / 2;
    }
    EllipseFit fit;
    fit.e = e;
    double sum = 0;
    for (Vec2 p : pts) {
        const double d = e.distanceTo(p);
        sum += d * d;
        fit.maxDev = std::max(fit.maxDev, d);
    }
    fit.rms = std::sqrt(sum / static_cast<double>(pts.size()));
    // How far round the points go, in drawing order.
    double total = 0, prev = e.parameterOf(pts.front());
    fit.tStart = prev;
    double lo = 0, hi = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const double t = e.parameterOf(pts[i]);
        double d = t - prev;
        while (d > kPi) d -= 2 * kPi;
        while (d < -kPi) d += 2 * kPi;
        total += d;
        lo = std::min(lo, total);
        hi = std::max(hi, total);
        prev = t;
    }
    fit.tEnd = prev;
    fit.sweep = std::min(hi - lo, 2 * kPi);
    fit.closed = fit.sweep > 1.75 * kPi;
    return fit;
}

}  // namespace pensketch
