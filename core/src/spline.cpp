#include "pensketch/spline.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

std::vector<double> splineKnots(std::size_t n, bool closed) {
    std::vector<double> k;
    if (closed) {
        for (std::size_t j = 0; j < n + 7; ++j) k.push_back((static_cast<double>(j) - 3.0) / static_cast<double>(n));
        return k;
    }
    if (n < 4) return k;
    const std::size_t spans = n - 3;
    for (int i = 0; i < 4; ++i) k.push_back(0.0);
    for (std::size_t i = 1; i < spans; ++i) k.push_back(static_cast<double>(i) / static_cast<double>(spans));
    for (int i = 0; i < 4; ++i) k.push_back(1.0);
    return k;
}

void splineBasis(std::size_t n, bool closed, double t, std::size_t idx[4], double w[4]) {
    if (closed) {
        // Uniform periodic cubic: span j uses control points j..j+3 (wrapping).
        t = t - std::floor(t);
        const double s = t * static_cast<double>(n);
        std::size_t j = static_cast<std::size_t>(s);
        if (j >= n) j = n - 1;
        const double u = s - static_cast<double>(j), u2 = u * u, u3 = u2 * u;
        w[0] = (1 - u) * (1 - u) * (1 - u) / 6.0;
        w[1] = (3 * u3 - 6 * u2 + 4) / 6.0;
        w[2] = (-3 * u3 + 3 * u2 + 3 * u + 1) / 6.0;
        w[3] = u3 / 6.0;
        for (int r = 0; r < 4; ++r) idx[r] = (j + static_cast<std::size_t>(r)) % n;
        return;
    }
    // Open, clamped: Cox-de Boor (The NURBS Book, A2.2).
    const std::vector<double> U = splineKnots(n, false);
    t = std::clamp(t, 0.0, 1.0);
    std::size_t k = 3;
    while (k + 1 < n && t >= U[k + 1]) ++k;
    double left[4] = {0, 0, 0, 0}, right[4] = {0, 0, 0, 0}, N[4] = {1, 0, 0, 0};
    for (int j = 1; j <= 3; ++j) {
        left[j] = t - U[k + 1 - static_cast<std::size_t>(j)];
        right[j] = U[k + static_cast<std::size_t>(j)] - t;
        double saved = 0;
        for (int r = 0; r < j; ++r) {
            const double den = right[r + 1] + left[j - r];
            const double temp = den != 0 ? N[r] / den : 0.0;
            N[r] = saved + right[r + 1] * temp;
            saved = left[j - r] * temp;
        }
        N[j] = saved;
    }
    for (int r = 0; r < 4; ++r) {
        idx[r] = k - 3 + static_cast<std::size_t>(r);
        w[r] = N[r];
    }
}

Vec2 splinePoint(const std::vector<Vec2>& ctrl, bool closed, double t) {
    const std::size_t n = ctrl.size();
    if (n == 0) return {};
    if (n < 4) return ctrl.front();
    std::size_t idx[4];
    double w[4];
    splineBasis(n, closed, t, idx, w);
    Vec2 p{0, 0};
    for (int r = 0; r < 4; ++r) p = p + ctrl[idx[r]] * w[r];
    return p;
}

namespace {

// Dense least squares by the normal equations, Gaussian elimination with pivoting.
bool solveNormal(std::vector<double>& A, std::vector<double>& b, std::size_t n) {
    for (std::size_t c = 0; c < n; ++c) {
        std::size_t piv = c;
        for (std::size_t r = c + 1; r < n; ++r)
            if (std::fabs(A[r * n + c]) > std::fabs(A[piv * n + c])) piv = r;
        if (std::fabs(A[piv * n + c]) < 1e-14) return false;
        if (piv != c) {
            for (std::size_t k = 0; k < n; ++k) std::swap(A[c * n + k], A[piv * n + k]);
            std::swap(b[c], b[piv]);
        }
        for (std::size_t r = c + 1; r < n; ++r) {
            const double f = A[r * n + c] / A[c * n + c];
            if (f == 0) continue;
            for (std::size_t k = c; k < n; ++k) A[r * n + k] -= f * A[c * n + k];
            b[r] -= f * b[c];
        }
    }
    for (std::size_t c = n; c-- > 0;) {
        double s = b[c];
        for (std::size_t k = c + 1; k < n; ++k) s -= A[c * n + k] * b[k];
        b[c] = s / A[c * n + c];
    }
    return true;
}

// Control point i = base + sum over unknowns of coef * x.
struct CtrlForm {
    Vec2 base{0, 0};
    int ux = -1, uy = -1;  // free point: its own x and y unknowns
    int ray = -1;          // or: base + dir * x[ray]
    Vec2 dir{0, 0};
};

SplineFit fitWith(const std::vector<Vec2>& pts, std::vector<double> params, std::size_t n,
                  const SplineFitOptions& o) {
    SplineFit out;
    // Unknowns.
    std::vector<CtrlForm> f(n);
    int nu = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (!o.closed && i == 0 && o.start) {
            f[i].base = *o.start;
        } else if (!o.closed && i + 1 == n && o.end) {
            f[i].base = *o.end;
        } else if (!o.closed && i == 1 && o.start && o.startDir && n >= 4) {
            f[i].base = *o.start;
            f[i].dir = normalized(*o.startDir);
            f[i].ray = nu++;
        } else if (!o.closed && i + 2 == n && o.end && o.endDir && n >= 4 && !(i == 1 && o.startDir)) {
            f[i].base = *o.end;
            f[i].dir = normalized(*o.endDir) * -1.0;
            f[i].ray = nu++;
        } else {
            f[i].ux = nu++;
            f[i].uy = nu++;
        }
    }
    const std::size_t N = static_cast<std::size_t>(nu);
    std::vector<double> A(N * N, 0.0), rhs(N, 0.0);
    // One row: value = sum coef[k] x[k] + c, target 0. Accumulate normal equations.
    std::vector<double> coef(N);
    auto addRow = [&](double weight, double c) {
        for (std::size_t a = 0; a < N; ++a) {
            if (coef[a] == 0) continue;
            rhs[a] -= weight * coef[a] * c;
            for (std::size_t b = 0; b < N; ++b) A[a * N + b] += weight * coef[a] * coef[b];
        }
    };
    // Adds sum_i w_i * C_i (component comp) minus target as a row.
    auto addCombo = [&](const std::vector<std::pair<std::size_t, double>>& terms, double target, int comp,
                        double weight) {
        std::fill(coef.begin(), coef.end(), 0.0);
        double c = -target;
        for (const auto& [i, w] : terms) {
            const CtrlForm& cf = f[i];
            c += w * (comp == 0 ? cf.base.x : cf.base.y);
            if (cf.ux >= 0) coef[static_cast<std::size_t>(comp == 0 ? cf.ux : cf.uy)] += w;
            if (cf.ray >= 0) coef[static_cast<std::size_t>(cf.ray)] += w * (comp == 0 ? cf.dir.x : cf.dir.y);
        }
        addRow(weight, c);
    };
    for (std::size_t k = 0; k < pts.size(); ++k) {
        std::size_t idx[4];
        double w[4];
        splineBasis(n, o.closed, params[k], idx, w);
        std::vector<std::pair<std::size_t, double>> terms;
        for (int r = 0; r < 4; ++r) terms.push_back({idx[r], w[r]});
        addCombo(terms, pts[k].x, 0, 1.0);
        addCombo(terms, pts[k].y, 1, 1.0);
    }
    // Bending penalty on the control polygon (keeps wobble out, fills sparse spans).
    const double lam = o.smooth * static_cast<double>(pts.size()) / static_cast<double>(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (!o.closed && (i == 0 || i + 1 == n)) continue;
        const std::size_t a = (i + n - 1) % n, b = (i + 1) % n;
        for (int comp = 0; comp < 2; ++comp) addCombo({{a, 1.0}, {i, -2.0}, {b, 1.0}}, 0.0, comp, lam);
    }
    if (N > 0 && !solveNormal(A, rhs, N)) return out;
    out.ctrl.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        const CtrlForm& cf = f[i];
        Vec2 p = cf.base;
        if (cf.ux >= 0) p = {rhs[static_cast<std::size_t>(cf.ux)], rhs[static_cast<std::size_t>(cf.uy)]};
        if (cf.ray >= 0) p = cf.base + cf.dir * rhs[static_cast<std::size_t>(cf.ray)];
        out.ctrl[i] = p;
    }
    return out;
}

void measure(const std::vector<Vec2>& pts, SplineFit& fit, bool closed, std::vector<double>* params) {
    const int samples = 400;
    std::vector<Vec2> poly;
    for (int i = 0; i <= samples; ++i) poly.push_back(splinePoint(fit.ctrl, closed, static_cast<double>(i) / samples));
    double sum = 0, worst = 0;
    for (std::size_t k = 0; k < pts.size(); ++k) {
        double best = 1e300, bestT = 0;
        for (int i = 0; i < samples; ++i) {
            double s = 0;
            const Vec2 c = closestPointOnSegment(pts[k], poly[static_cast<std::size_t>(i)],
                                                 poly[static_cast<std::size_t>(i) + 1], &s);
            const double d = distance(pts[k], c);
            if (d < best) {
                best = d;
                bestT = (i + s) / samples;
            }
        }
        // Refine on the curve itself (the polyline is only a first guess).
        {
            double lo = bestT - 1.0 / samples, hi = bestT + 1.0 / samples;
            if (!closed) {
                lo = std::max(lo, 0.0);
                hi = std::min(hi, 1.0);
            }
            auto dist = [&](double t) { return distance(pts[k], splinePoint(fit.ctrl, closed, t)); };
            for (int it = 0; it < 30; ++it) {
                const double m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
                if (dist(m1) < dist(m2)) hi = m2;
                else lo = m1;
            }
            const double t = 0.5 * (lo + hi), d = dist(t);
            if (d < best) {
                best = d;
                bestT = closed ? t - std::floor(t) : t;
            }
        }
        sum += best * best;
        worst = std::max(worst, best);
        if (params) (*params)[k] = std::min(bestT, closed ? std::nextafter(1.0, 0.0) : 1.0);
    }
    fit.rms = pts.empty() ? 0 : std::sqrt(sum / static_cast<double>(pts.size()));
    fit.maxErr = worst;
}

}  // namespace

SplineFit fitSpline(const std::vector<Vec2>& pts, const SplineFitOptions& o) {
    SplineFit best;
    if (pts.size() < 2) return best;
    // Chord-length parameters.
    std::vector<double> chord(pts.size(), 0.0);
    for (std::size_t k = 1; k < pts.size(); ++k) chord[k] = chord[k - 1] + distance(pts[k - 1], pts[k]);
    double total = chord.back() + (o.closed ? distance(pts.back(), pts.front()) : 0.0);
    if (total <= 0) return best;
    for (auto& c : chord) c /= total;
    if (o.params.size() == pts.size()) chord = o.params;

    auto fitN = [&](int n) {
        std::vector<double> params = chord;
        SplineFit fit;
        for (int pass = 0; pass < std::max(1, o.passes); ++pass) {  // fit, then move each point's parameter to its nearest spot
            fit = fitWith(pts, params, static_cast<std::size_t>(n), o);
            if (fit.ctrl.empty()) break;
            measure(pts, fit, o.closed, &params);
        }
        return fit;
    };
    // The fewest control points that are within tolerance and that one more
    // would not noticeably improve. Within tolerance alone is not enough: with
    // wobbly ink the wobble itself uses up much of the tolerance, and a
    // spline that misses the intended shape can still score inside it.
    const int lo = std::max(4, o.minCtrl), hi = std::max(lo, o.maxCtrl);
    SplineFit cur = fitN(lo);
    for (int n = lo; n <= hi; ++n) {
        if (!cur.ctrl.empty() && (best.ctrl.empty() || cur.rms < best.rms)) best = cur;
        if (n == hi) break;
        SplineFit next = fitN(n + 1);
        if (!cur.ctrl.empty() && cur.rms <= o.tolMm && (next.ctrl.empty() || next.rms >= 0.9 * cur.rms)) return cur;
        cur = std::move(next);
    }
    return best;
}

}  // namespace pensketch
