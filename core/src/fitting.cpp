#include "pensketch/fitting.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pensketch {

namespace {

constexpr double kDeg = kPi / 180.0;

// Solves a 3x3 system in place (Gaussian elimination, partial pivoting).
bool solve3(double m[3][4]) {
    for (int c = 0; c < 3; ++c) {
        int piv = c;
        for (int r = c + 1; r < 3; ++r)
            if (std::fabs(m[r][c]) > std::fabs(m[piv][c])) piv = r;
        if (std::fabs(m[piv][c]) < 1e-14) return false;
        if (piv != c)
            for (int k = 0; k < 4; ++k) std::swap(m[c][k], m[piv][k]);
        for (int r = 0; r < 3; ++r) {
            if (r == c) continue;
            const double f = m[r][c] / m[c][c];
            for (int k = c; k < 4; ++k) m[r][k] -= f * m[c][k];
        }
    }
    for (int r = 0; r < 3; ++r) m[r][3] /= m[r][r];
    return true;
}

void circleErrors(const std::vector<Vec2>& pts, CircleFit& f) {
    double sum = 0, mx = 0;
    for (Vec2 p : pts) {
        const double e = std::fabs(distance(p, f.centre) - f.radius);
        sum += e * e;
        mx = std::max(mx, e);
    }
    f.rms = std::sqrt(sum / static_cast<double>(pts.size()));
    f.maxErr = mx;
}

// Total angle swept around a centre, following the points.
double sweptAngle(const std::vector<Vec2>& pts, Vec2 c) {
    double total = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        double d = std::atan2(pts[i].y - c.y, pts[i].x - c.x) -
                   std::atan2(pts[i - 1].y - c.y, pts[i - 1].x - c.x);
        while (d > kPi) d -= 2 * kPi;
        while (d < -kPi) d += 2 * kPi;
        total += d;
    }
    return total;
}

Vec2 lineIntersection(Vec2 p1, Vec2 d1, Vec2 p2, Vec2 d2, bool& ok) {
    const double den = cross(d1, d2);
    ok = std::fabs(den) > 1e-9;
    if (!ok) return {};
    const double t = cross(p2 - p1, d2) / den;
    return p1 + d1 * t;
}

// Where segments p0-p1 and q0-q1 cross, if they do.
bool segmentsCross(Vec2 p0, Vec2 p1, Vec2 q0, Vec2 q1, Vec2& x) {
    const Vec2 r = p1 - p0, s = q1 - q0;
    const double den = cross(r, s);
    if (std::fabs(den) < 1e-12) return false;
    const double t = cross(q0 - p0, s) / den, u = cross(q0 - p0, r) / den;
    if (t < 0 || t > 1 || u < 0 || u > 1) return false;
    x = p0 + r * t;
    return true;
}

std::vector<Vec2> slice(const std::vector<Vec2>& pts, std::size_t from, std::size_t to) {
    return {pts.begin() + static_cast<std::ptrdiff_t>(from), pts.begin() + static_cast<std::ptrdiff_t>(to) + 1};
}

struct Piece {
    Primitive prim;
    std::size_t from, to;  // indices into the resampled points
    int run = 0;           // which run between corners it came from
};

class Fitter {
public:
    Fitter(const std::vector<Vec2>& pts, const FitOptions& o) : pts_(pts), o_(o) {}

    // Is pts_[from..to] acceptable as one line? Hand-drawn lines bow and
    // wobble, so the allowance grows with the line's length.
    bool lineFits(const std::vector<Vec2>& seg, double* sse = nullptr) const {
        const LineFit lf = fitLine(seg);
        const double len = pathLength(seg);
        if (sse) *sse = lf.rms * lf.rms * static_cast<double>(seg.size());
        if (seg.size() <= 3) return true;
        if (lf.rms > std::max(o_.jitterMm, o_.lineRmsFraction * len) ||
            lf.maxErr > std::max(2.5 * o_.jitterMm, o_.lineMaxFraction * len))
            return false;
        // A bowed line still heads roughly along itself at both ends; a line
        // that runs on into a curve (a slot's straight side into its round
        // end) turns away at one end.
        if (seg.size() >= 10) {
            const Vec2 dir = normalized(lf.b - lf.a);
            const std::size_t k = seg.size() / 5;
            const double cosLimit = std::cos(o_.lineEndTurnDeg * kDeg);
            for (const auto& ends : {std::make_pair(seg.front(), seg[k]), std::make_pair(seg[seg.size() - 1 - k], seg.back())}) {
                const Vec2 d = ends.second - ends.first;
                if (length(d) > 3.0 * o_.jitterMm && dot(normalized(d), dir) < cosLimit) return false;
            }
        }
        return true;
    }

    // Is it acceptable as one arc? Only clearly curved runs count: flatter
    // ones are lines.
    bool arcFits(const std::vector<Vec2>& seg, Primitive* out = nullptr, double* sse = nullptr) const {
        if (seg.size() < 5) return false;
        const CircleFit cf = fitCircle(seg);
        if (!cf.ok) return false;
        const double s = std::fabs(sweptAngle(seg, cf.centre));
        if (s < o_.minArcSweepDeg * kDeg || s > 2 * kPi * 0.95) return false;
        if (cf.rms > std::max(o_.jitterMm, o_.arcRmsFraction * cf.radius) ||
            cf.maxErr > std::max(2.5 * o_.jitterMm, o_.arcMaxFraction * cf.radius))
            return false;
        if (out) {
            auto onCircle = [&](Vec2 p) { return cf.centre + normalized(p - cf.centre) * cf.radius; };
            *out = Primitive::arcThrough(onCircle(seg.front()), onCircle(seg[seg.size() / 2]), onCircle(seg.back()));
        }
        if (sse) *sse = cf.rms * cf.rms * static_cast<double>(seg.size());
        return true;
    }

    // One line, else one arc. Lines win whenever they are acceptable.
    bool fitOne(std::size_t from, std::size_t to, Primitive& out, double* sse = nullptr) const {
        const std::vector<Vec2> seg = slice(pts_, from, to);
        if (lineFits(seg, sse)) {
            out = Primitive::line(seg.front(), seg.back());
            return true;
        }
        return arcFits(seg, &out, sse);
    }

    // Covers pts_[from..to] with the fewest acceptable pieces (lines before
    // arcs, ties broken by the smaller error): the simplest explanation of
    // the ink, not the most detailed one.
    void segmentRun(std::size_t from, std::size_t to, int run, std::vector<Piece>& out) const {
        const std::size_t m = to - from + 1;
        if (m < 2) return;
        constexpr int kNone = std::numeric_limits<int>::max();
        std::vector<int> count(m, kNone);
        std::vector<double> err(m, 0.0);
        std::vector<std::size_t> prev(m, 0);
        std::vector<Primitive> prim(m);
        count[0] = 0;
        for (std::size_t j = 1; j < m; ++j) {
            for (std::size_t i = 0; i < j; ++i) {
                if (count[i] == kNone) continue;
                if (j - i < 3 && !(i == 0 && j == m - 1)) continue;  // no slivers
                if (count[i] + 1 > count[j]) continue;
                Primitive p;
                double e = 0;
                if (!fitOne(from + i, from + j, p, &e)) continue;
                const int c = count[i] + 1;
                const double total = err[i] + e;
                if (c < count[j] || (c == count[j] && total < err[j])) {
                    count[j] = c;
                    err[j] = total;
                    prev[j] = i;
                    prim[j] = p;
                }
            }
        }
        if (count[m - 1] == kNone) {  // nothing acceptable: straight pieces between points
            for (std::size_t i = from; i < to; ++i) out.push_back({Primitive::line(pts_[i], pts_[i + 1]), i, i + 1, run});
            return;
        }
        std::vector<Piece> rev;
        for (std::size_t j = m - 1; j > 0; j = prev[j]) rev.push_back({prim[j], from + prev[j], from + j, run});
        out.insert(out.end(), rev.rbegin(), rev.rend());
    }

    // Distance from the primitive's whole line or circle (not just its ends).
    static double offPrimitive(const Primitive& p, Vec2 q) {
        if (p.kind == PrimitiveKind::Line) {
            const Vec2 d = p.b - p.a;
            const double len = length(d);
            if (len < 1e-12) return distance(p.a, q);
            return std::fabs(cross(d, q - p.a)) / len;
        }
        return std::fabs(distance(q, p.centre) - p.radius);
    }

    // How far one line fitted from `anchor` reaches towards `limit`.
    std::size_t reachLine(std::size_t anchor, std::size_t limit, bool forward) const {
        std::size_t best = anchor;
        int misses = 0;
        const std::size_t span = forward ? limit - anchor : anchor - limit;
        for (std::size_t n = 2; n <= span && misses < 4; ++n) {
            const std::size_t other = forward ? anchor + n : anchor - n;
            if (lineFits(slice(pts_, std::min(anchor, other), std::max(anchor, other)))) {
                best = other;
                misses = 0;
            } else {
                ++misses;
            }
        }
        return best;
    }

    // Pen hooks: overshooting a corner and coming back, or a flick as the pen
    // lands or lifts, leaves a short spur at the start or end of a run between
    // corners. Returns how many points to skip at that end: kept only when
    // a line then reaches much further than the points given up, and those
    // points clearly leave that line. join() later closes the gap.
    std::size_t hookTrim(std::size_t from, std::size_t to, bool atStart) const {
        if (to - from < 8) return 0;
        if (lineFits(slice(pts_, from, to))) return 0;  // one line already covers the run
        const double segLen = pathLength(slice(pts_, from, to));
        const double hookLen = std::max(3.0 * o_.jitterMm, std::min(0.15 * segLen, o_.maxHookMm));
        const std::size_t limit = atStart ? to : from;
        auto gained = [&](std::size_t anchor) {
            const std::size_t r = reachLine(anchor, limit, atStart);
            return atStart ? r - from : to - r;
        };
        const std::size_t base = gained(atStart ? from : to);
        std::size_t bestSkip = 0, bestGain = base;
        double walked = 0;
        for (std::size_t k = 1; k + 4 < to - from; ++k) {
            const std::size_t a = atStart ? from + k : to - k;
            walked += distance(pts_[a], pts_[atStart ? a - 1 : a + 1]);
            if (walked > hookLen) break;
            const std::size_t g = gained(a);
            if (g > bestGain) {
                bestGain = g;
                bestSkip = k;
            }
        }
        if (bestSkip == 0 || bestGain < base + 3 * bestSkip) return 0;
        const std::size_t a = atStart ? from + bestSkip : to - bestSkip;
        const std::size_t r = reachLine(a, limit, atStart);
        const LineFit lf = fitLine(slice(pts_, std::min(a, r), std::max(a, r)));
        const Primitive piece = Primitive::line(lf.a, lf.b);
        double off = 0;
        for (std::size_t k = 0; k < bestSkip; ++k)
            off = std::max(off, offPrimitive(piece, pts_[atStart ? from + k : to - k]));
        return off > std::max(2.0 * o_.jitterMm, 3.0 * lf.rms) ? bestSkip : 0;
    }

    // Merges neighbouring lines when one line still fits: a bowed or dented
    // line the segmentation split (same run, no corner between them), or a
    // "corner" that barely turns (a wobble the corner finder took for one).
    void mergeLines(std::vector<Piece>& pieces) const {
        const double cosFalseCorner = std::cos(0.5 * o_.cornerAngleDeg * kDeg);
        for (std::size_t i = 0; i + 1 < pieces.size();) {
            Piece& p = pieces[i];
            const Piece& q = pieces[i + 1];
            if (p.prim.kind == PrimitiveKind::Line && q.prim.kind == PrimitiveKind::Line && p.to == q.from &&
                (p.run == q.run ||
                 dot(normalized(p.prim.b - p.prim.a), normalized(q.prim.b - q.prim.a)) >= cosFalseCorner)) {
                const std::vector<Vec2> seg = slice(pts_, p.from, q.to);
                if (lineFits(seg)) {
                    p.prim = Primitive::line(seg.front(), seg.back());
                    p.to = q.to;
                    pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(i) + 1);
                    continue;
                }
            }
            ++i;
        }
    }

    // Sum of squared distances from the best two lines (split anywhere).
    double twoLineSse(std::size_t from, std::size_t to) const {
        double best = 1e300;
        for (std::size_t k = from + 2; k + 2 <= to; ++k) {
            const LineFit a = fitLine(slice(pts_, from, k)), b = fitLine(slice(pts_, k, to));
            best = std::min(best, a.rms * a.rms * static_cast<double>(k - from + 1) +
                                      b.rms * b.rms * static_cast<double>(to - k + 1));
        }
        return best;
    }

    // An arc is only believed when it explains the ink clearly better than
    // two straight lines with a bend: otherwise it is a rounded corner
    // between lines (a chamfer drawn quickly, say).
    bool arcBeatsBend(std::size_t from, std::size_t to) const {
        if (to - from < 6) return false;
        const CircleFit cf = fitCircle(slice(pts_, from, to));
        if (!cf.ok) return false;
        const double arcSse = cf.rms * cf.rms * static_cast<double>(to - from + 1);
        return arcSse < 0.5 * twoLineSse(from, to);
    }

    // Arcs that a bend explains better become two lines.
    void splitBends(std::vector<Piece>& pieces) const {
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            Piece& p = pieces[i];
            if (p.prim.kind != PrimitiveKind::Arc || arcBeatsBend(p.from, p.to)) continue;
            std::size_t bestK = 0;
            double best = 1e300;
            for (std::size_t k = p.from + 2; k + 2 <= p.to; ++k) {
                const LineFit a = fitLine(slice(pts_, p.from, k)), b = fitLine(slice(pts_, k, p.to));
                const double e = a.rms * a.rms * static_cast<double>(k - p.from + 1) +
                                 b.rms * b.rms * static_cast<double>(p.to - k + 1);
                if (e < best) { best = e; bestK = k; }
            }
            if (bestK == 0) continue;
            Piece second{Primitive::line(pts_[bestK], pts_[p.to]), bestK, p.to, p.run};
            p.prim = Primitive::line(pts_[p.from], pts_[bestK]);
            p.to = bestK;
            pieces.insert(pieces.begin() + static_cast<std::ptrdiff_t>(i) + 1, second);
            ++i;
        }
    }

    static double sseOf(const LineFit& f, std::size_t n) { return f.rms * f.rms * static_cast<double>(n); }

    // Two lines from the same run that turn sharply where no corner was
    // seen: the turn was smooth, a rounded corner (fillet). Puts an arc
    // between them when line, arc, line explains the ink far better than a
    // sharp bend does (a chamfer drawn quickly stays two lines).
    void recoverFillets(std::vector<Piece>& pieces) const {
        const double cosCorner = std::cos(o_.cornerAngleDeg * kDeg);
        for (std::size_t i = 0; i + 1 < pieces.size(); ++i) {
            Piece& p = pieces[i];
            Piece& q = pieces[i + 1];
            if (p.run != q.run || p.to != q.from || p.prim.kind != PrimitiveKind::Line ||
                q.prim.kind != PrimitiveKind::Line)
                continue;
            if (dot(normalized(p.prim.b - p.prim.a), normalized(q.prim.b - q.prim.a)) > cosCorner) continue;
            const double bendSse = sseOf(fitLine(slice(pts_, p.from, p.to)), p.to - p.from + 1) +
                                   sseOf(fitLine(slice(pts_, q.from, q.to)), q.to - q.from + 1);
            double best = 0.35 * bendSse;
            std::size_t bk1 = 0, bk2 = 0;
            Primitive bestArc;
            for (std::size_t k1 = p.from + 3; k1 < p.to; ++k1)
                for (std::size_t k2 = q.from + 1; k2 + 3 <= q.to; ++k2) {
                    if (k2 < k1 + 4) continue;
                    const auto l1 = slice(pts_, p.from, k1), l2 = slice(pts_, k2, q.to);
                    const LineFit f1 = fitLine(l1), f2 = fitLine(l2);
                    double e = sseOf(f1, l1.size()) + sseOf(f2, l2.size());
                    if (e >= best) continue;
                    Primitive arc;
                    double arcSse = 0;
                    if (!arcFits(slice(pts_, k1, k2), &arc, &arcSse)) continue;
                    e += arcSse;
                    if (e >= best || !lineFits(l1) || !lineFits(l2)) continue;
                    best = e;
                    bk1 = k1;
                    bk2 = k2;
                    bestArc = arc;
                }
            if (bk1 == 0) continue;
            const int run = p.run;
            const std::size_t qTo = q.to;
            p.prim = Primitive::line(pts_[p.from], pts_[bk1]);
            p.to = bk1;
            Piece arcPiece{bestArc, bk1, bk2, run};
            Piece last{Primitive::line(pts_[bk2], pts_[qTo]), bk2, qTo, run};
            pieces[i + 1] = last;
            pieces.insert(pieces.begin() + static_cast<std::ptrdiff_t>(i) + 1, arcPiece);
            ++i;
        }
    }

    // Corner detection also fires inside tight arcs (the round end of a
    // slot). Neighbouring pieces that together make one clear arc merge.
    void mergeIntoArcs(std::vector<Piece>& pieces) const {
        for (std::size_t i = 0; i + 1 < pieces.size();) {
            const Piece& p = pieces[i];
            const Piece& q = pieces[i + 1];
            Primitive arc;
            if (p.to == q.from && arcFits(slice(pts_, p.from, q.to), &arc) && arcBeatsBend(p.from, q.to)) {
                pieces[i].prim = arc;
                pieces[i].to = q.to;
                pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(i) + 1);
                continue;
            }
            ++i;
        }
    }

    // Fits pts_[from..to] as the given kind; returns the rms error.
    double fitAs(std::size_t from, std::size_t to, PrimitiveKind kind, Primitive& out) const {
        const std::vector<Vec2> seg = slice(pts_, from, to);
        if (kind == PrimitiveKind::Arc && seg.size() >= 3) {
            const CircleFit cf = fitCircle(seg);
            if (cf.ok) {
                auto onCircle = [&](Vec2 p) { return cf.centre + normalized(p - cf.centre) * cf.radius; };
                out = Primitive::arcThrough(onCircle(seg.front()), onCircle(seg[seg.size() / 2]), onCircle(seg.back()));
                return cf.rms;
            }
        }
        const LineFit lf = fitLine(seg);
        out = Primitive::line(seg.front(), seg.back());
        return lf.rms;
    }

    // Slides each smooth hand-over (line into arc) to where the two pieces
    // fit best. Corners between lines stay where corner detection put them.
    void refineBoundaries(std::vector<Piece>& pieces) const {
        for (std::size_t i = 0; i + 1 < pieces.size(); ++i) {
            Piece& p = pieces[i];
            Piece& q = pieces[i + 1];
            if (p.to != q.from) continue;  // a hook was cut out between them
            if (p.prim.kind == PrimitiveKind::Line && q.prim.kind == PrimitiveKind::Line) continue;
            const std::size_t lo = p.from + 3, hi = q.to >= 3 ? q.to - 3 : 0;
            if (lo >= hi) continue;
            std::size_t bestK = p.to;
            double bestCost = 1e300;
            for (std::size_t k = lo; k <= hi; ++k) {
                Primitive a, b;
                const double na = static_cast<double>(k - p.from + 1), nb = static_cast<double>(q.to - k + 1);
                const double ra = fitAs(p.from, k, p.prim.kind, a), rb = fitAs(k, q.to, q.prim.kind, b);
                const double cost = ra * ra * na + rb * rb * nb;
                if (cost < bestCost) { bestCost = cost; bestK = k; }
            }
            if (bestK != p.to) {
                fitAs(p.from, bestK, p.prim.kind, p.prim);
                fitAs(bestK, q.to, q.prim.kind, q.prim);
                p.to = bestK;
                q.from = bestK;
            }
        }
    }

    // Merges neighbouring arcs on (nearly) the same circle.
    void mergeArcs(std::vector<Piece>& pieces) const {
        for (std::size_t i = 0; i + 1 < pieces.size();) {
            Primitive merged;
            if (pieces[i].prim.kind == PrimitiveKind::Arc && pieces[i + 1].prim.kind == PrimitiveKind::Arc &&
                arcFits(slice(pts_, pieces[i].from, pieces[i + 1].to), &merged)) {
                pieces[i].prim = merged;
                pieces[i].to = pieces[i + 1].to;
                pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            } else {
                ++i;
            }
        }
    }

    // Short scraps between two lines (a messy corner, or the seam where a
    // loop was closed) are dropped; the lines
    // then meet at their intersection when joined.
    void dropScraps(std::vector<Piece>& pieces, double size, bool closed) const {
        const double small = std::max(3.0 * o_.jitterMm, o_.scrapFraction * size);
        bool changed = true;
        while (changed && pieces.size() > 2) {
            changed = false;
            const std::size_t n = pieces.size();
            for (std::size_t i = 0; i < n; ++i) {
                if (length(pieces[i].prim) >= small) continue;
                // A group of short pieces from i to j (inclusive).
                std::size_t j = i, count = 1;
                double total = length(pieces[i].prim);
                while (count < n - 2 && length(pieces[(j + 1) % n].prim) < small && (closed || j + 1 < n)) {
                    j = (j + 1) % n;
                    total += length(pieces[j].prim);
                    ++count;
                }
                if (!closed && (i == 0 || j + 1 >= n)) continue;
                const Piece& a = pieces[(i + n - 1) % n];
                const Piece& b = pieces[(j + 1) % n];
                if (a.prim.kind != PrimitiveKind::Line || b.prim.kind != PrimitiveKind::Line) continue;
                if (total >= 0.35 * std::min(length(a.prim), length(b.prim))) continue;
                for (std::size_t k = 0; k < count; ++k) {
                    const std::size_t at = i < pieces.size() ? i : 0;
                    pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(at));
                }
                changed = true;
                break;
            }
        }
    }

    // In a closed shape, the first and last pieces may be one line or arc the pen
    // started in the middle of. Joins them if so (ends are already shared).
    void mergeAcrossStart(std::vector<Piece>& pieces) const {
        if (pieces.size() < 3) return;
        Primitive& first = pieces.front().prim;
        const Primitive& last = pieces.back().prim;
        if (first.kind == PrimitiveKind::Line && last.kind == PrimitiveKind::Line) {
            // The loop was started at a "corner" that barely turns.
            if (dot(normalized(first.b - first.a), normalized(last.b - last.a)) < std::cos(0.5 * o_.cornerAngleDeg * kDeg))
                return;
            std::vector<Vec2> seg = slice(pts_, pieces.back().from, pieces.back().to);
            const auto rest = slice(pts_, pieces.front().from, pieces.front().to);
            seg.insert(seg.end(), rest.begin() + 1, rest.end());
            if (!lineFits(seg)) return;
            first = Primitive::line(last.a, first.b);
            pieces.pop_back();
            return;
        }
        if (first.kind != PrimitiveKind::Arc || last.kind != PrimitiveKind::Arc) return;
        const double rmax = std::max(first.radius, last.radius);
        if (distance(first.centre, last.centre) > std::max(2 * o_.jitterMm, 0.1 * rmax) ||
            std::fabs(first.radius - last.radius) > std::max(2 * o_.jitterMm, 0.1 * rmax))
            return;
        first = Primitive::arcThrough(last.a, first.a, first.b);
        pieces.pop_back();
    }

    // Replaces each line's ends with its best-fit line through its points.
    void refineLines(std::vector<Piece>& pieces) const {
        for (auto& p : pieces) {
            if (p.prim.kind != PrimitiveKind::Line) continue;
            const LineFit lf = fitLine(slice(pts_, p.from, p.to));
            p.prim.a = lf.a;
            p.prim.b = lf.b;
        }
    }

    // Moves the shared end of two neighbouring pieces to one point: where
    // two lines cross if that is near, else halfway.
    void join(Piece& p, Piece& q) const {
        const Vec2 rawCorner = pts_[p.to];
        Vec2 joint = (p.prim.b + q.prim.a) * 0.5;
        if (p.prim.kind == PrimitiveKind::Line && q.prim.kind == PrimitiveKind::Line) {
            const Vec2 d1 = normalized(p.prim.b - p.prim.a), d2 = normalized(q.prim.b - q.prim.a);
            if (std::fabs(cross(d1, d2)) > std::sin(10 * kDeg)) {
                bool ok = false;
                const Vec2 x = lineIntersection(p.prim.a, d1, q.prim.a, d2, ok);
                const double reach = 3.0 * o_.jitterMm + 0.25 * std::min(length(p.prim), length(q.prim)) +
                                     distance(rawCorner, pts_[q.from]);
                if (ok && distance(x, rawCorner) <= reach) joint = x;
            }
        }
        setEnd(p.prim, joint, true);
        setEnd(q.prim, joint, false);
    }

    static void setEnd(Primitive& prim, Vec2 v, bool end) {
        if (prim.kind == PrimitiveKind::Line) {
            (end ? prim.b : prim.a) = v;
        } else if (prim.kind == PrimitiveKind::Arc) {
            const Vec2 mid = pointAt(prim, 0.5);
            prim = end ? Primitive::arcThrough(prim.a, mid, v) : Primitive::arcThrough(v, mid, prim.b);
        }
    }

private:
    const std::vector<Vec2>& pts_;
    const FitOptions& o_;
};

// A flick as the pen lands or lifts: a short first or last run that doubles
// back on the run next to it, or a short tick at any angle. It is dropped
// rather than fitted.
void dropEndSpurs(const std::vector<Vec2>& pts, std::vector<std::size_t>& corners, const FitOptions& o) {
    auto runLength = [&](std::size_t a, std::size_t b) { return pathLength(slice(pts, a, b)); };
    auto isSpur = [&](std::size_t tip, std::size_t corner, std::size_t far) {
        const double spurLen = runLength(std::min(tip, corner), std::max(tip, corner));
        const double nextLen = runLength(std::min(corner, far), std::max(corner, far));
        // However long the next run, a spur is never more than a hook's length:
        // a longer first or last run is ink that was meant (a straight start).
        const double cap = std::max(o.maxHookMm, 4.0 * o.jitterMm);
        if (spurLen > cap) return false;
        if (spurLen <= std::max(4.0 * o.jitterMm, std::min(0.2 * nextLen, cap))) return true;  // a short tick
        if (spurLen > std::max(4.0 * o.jitterMm, 0.3 * nextLen)) return false;
        const Vec2 dSpur = normalized(corner > tip ? pts[corner] - pts[tip] : pts[tip] - pts[corner]);
        const Vec2 dNext = normalized(far > corner ? pts[far] - pts[corner] : pts[corner] - pts[far]);
        return dot(dSpur, dNext) < 0;  // travel along the spur, then along the run: a hook turns back
    };
    if (corners.size() >= 3 && isSpur(corners[0], corners[1], corners[2])) corners.erase(corners.begin());
    const std::size_t n = corners.size();
    if (n >= 3 && isSpur(corners[n - 1], corners[n - 2], corners[n - 3])) corners.pop_back();
}

// Finds the loop in a stroke meant to be closed: the ends meet, or the pen
// crossed or came back near its own path (circles are often drawn with a
// lead-in or an overlap). Cuts the stroke down to that loop. Returns false
// for an open stroke.
bool extractLoop(std::vector<Vec2>& pts, double closeTol, std::vector<Vec2>* headOut = nullptr,
                 std::vector<Vec2>* tailOut = nullptr) {
    const std::size_t n = pts.size();
    if (n < 8) return false;
    std::vector<double> at(n, 0.0);  // path length to each point
    for (std::size_t i = 1; i < n; ++i) at[i] = at[i - 1] + distance(pts[i - 1], pts[i]);
    const double total = at[n - 1];
    const double edge = 0.35 * total;  // tails are looked for in the first and last 35%
    auto cut = [&](std::size_t from, std::size_t to, Vec2 seam) {
        // What is left either side of the loop: a lead-in and an overlap.
        if (headOut) {
            headOut->assign(pts.begin(), pts.begin() + static_cast<std::ptrdiff_t>(from));
            headOut->push_back(seam);
        }
        if (tailOut) {
            tailOut->assign(1, seam);
            tailOut->insert(tailOut->end(), pts.begin() + static_cast<std::ptrdiff_t>(to) + 1, pts.end());
        }
        std::vector<Vec2> loop{seam};
        loop.insert(loop.end(), pts.begin() + static_cast<std::ptrdiff_t>(from),
                    pts.begin() + static_cast<std::ptrdiff_t>(to) + 1);
        loop.push_back(seam);
        pts = std::move(loop);
    };
    // 1. The path crosses itself near its ends (an overlap or a lead-in):
    //    keep the longest loop between crossings, drop the tails.
    {
        std::size_t bi = 0, bj = 0;
        Vec2 bx;
        double bestLoop = 0.5 * total;  // the loop must be most of the stroke
        for (std::size_t i = 0; i + 1 < n && at[i] <= edge; ++i)
            for (std::size_t j = n - 2; j > i + 2 && total - at[j] <= edge; --j) {
                const double loop = at[j] - at[i];
                if (loop <= bestLoop) break;
                Vec2 x;
                if (segmentsCross(pts[i], pts[i + 1], pts[j], pts[j + 1], x)) {
                    bestLoop = loop; bi = i + 1; bj = j; bx = x;
                    break;
                }
            }
        if (bj > bi) {
            cut(bi, bj, bx);
            return true;
        }
    }
    // 2. The ends meet.
    if (distance(pts.front(), pts.back()) <= closeTol) return true;
    // 3. One end comes back near the path just after (or before) the other end.
    std::size_t bi = 0, bj = 0;
    double bestD = closeTol;
    for (std::size_t i = 0; i < n && at[i] <= edge; ++i) {
        const double d = distance(pts[i], pts[n - 1]);
        if (d < bestD) { bestD = d; bi = i; bj = n - 1; }
    }
    for (std::size_t j = n - 1; j > 0 && total - at[j] <= edge; --j) {
        const double d = distance(pts[0], pts[j]);
        if (d < bestD) { bestD = d; bi = 0; bj = j; }
    }
    if (bj == 0 || at[bj] - at[bi] < 0.5 * total) return false;
    cut(bi, bj, (pts[bi] + pts[bj]) * 0.5);
    return true;
}

// Sharp turns over a short stretch: what tells a rough square from a rough
// circle.
int sharpTurns(const std::vector<Vec2>& pts, double window, double minTurnDeg) {
    const std::size_t n = pts.size();
    if (n < 5) return 0;
    std::size_t k = 1;
    while (k < n / 4 && distance(pts[0], pts[k]) < window) ++k;
    int turns = 0;
    const double cosLimit = std::cos(minTurnDeg * kDeg);
    // Skips the seam where the loop was closed: a kink there says nothing.
    for (std::size_t i = k; i + k < n;) {
        const Vec2 a = pts[i - k], b = pts[i], c = pts[i + k];
        if (dot(normalized(b - a), normalized(c - b)) < cosLimit) {
            ++turns;
            i += 2 * k;  // one turn, not several
        } else {
            ++i;
        }
    }
    return turns;
}

}  // namespace

double pathLength(const std::vector<Vec2>& pts) {
    double len = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) len += distance(pts[i - 1], pts[i]);
    return len;
}

LineFit fitLine(const std::vector<Vec2>& pts) {
    LineFit f;
    if (pts.empty()) return f;
    if (pts.size() == 1) {
        f.a = f.b = pts[0];
        return f;
    }
    Vec2 mean;
    for (Vec2 p : pts) mean += p;
    mean = mean / static_cast<double>(pts.size());
    double sxx = 0, syy = 0, sxy = 0;
    for (Vec2 p : pts) {
        const Vec2 d = p - mean;
        sxx += d.x * d.x;
        syy += d.y * d.y;
        sxy += d.x * d.y;
    }
    // Principal direction of the 2x2 covariance matrix.
    const double angle = 0.5 * std::atan2(2.0 * sxy, sxx - syy);
    Vec2 dir{std::cos(angle), std::sin(angle)};
    if (sxx + syy < 1e-18) dir = normalized(pts.back() - pts.front());
    if (dot(dir, pts.back() - pts.front()) < 0) dir = dir * -1.0;
    f.a = mean + dir * dot(pts.front() - mean, dir);
    f.b = mean + dir * dot(pts.back() - mean, dir);
    double sum = 0;
    const Vec2 n = perp(dir);
    for (Vec2 p : pts) {
        const double e = std::fabs(dot(p - mean, n));
        sum += e * e;
        f.maxErr = std::max(f.maxErr, e);
    }
    f.rms = std::sqrt(sum / static_cast<double>(pts.size()));
    return f;
}

CircleFit fitCircle(const std::vector<Vec2>& pts) {
    CircleFit f;
    if (pts.size() < 3) return f;
    // Centre the data for numerical stability.
    Vec2 mean;
    for (Vec2 p : pts) mean += p;
    mean = mean / static_cast<double>(pts.size());
    // Kasa: minimise sum (x^2 + y^2 + D x + E y + F)^2.
    double m[3][4] = {};
    for (Vec2 p0 : pts) {
        const Vec2 p = p0 - mean;
        const double z = p.x * p.x + p.y * p.y;
        const double row[3] = {p.x, p.y, 1.0};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) m[i][j] += row[i] * row[j];
            m[i][3] -= row[i] * z;
        }
    }
    if (!solve3(m)) return f;
    Vec2 c{-m[0][3] / 2.0, -m[1][3] / 2.0};
    double r2 = c.x * c.x + c.y * c.y - m[2][3];
    if (!(r2 > 0)) return f;
    double r = std::sqrt(r2);

    // Gauss-Newton on the geometric distance.
    for (int iter = 0; iter < 20; ++iter) {
        double a[3][4] = {};
        for (Vec2 p0 : pts) {
            const Vec2 p = p0 - mean;
            const Vec2 d = p - c;
            const double dist = length(d);
            if (dist < 1e-12) continue;
            const double res = dist - r;
            const double j[3] = {-d.x / dist, -d.y / dist, -1.0};
            for (int i = 0; i < 3; ++i) {
                for (int k = 0; k < 3; ++k) a[i][k] += j[i] * j[k];
                a[i][3] -= j[i] * res;
            }
        }
        if (!solve3(a)) break;
        c += Vec2{a[0][3], a[1][3]};
        r += a[2][3];
        if (std::fabs(a[0][3]) + std::fabs(a[1][3]) + std::fabs(a[2][3]) < 1e-12 * (1 + r)) break;
    }
    if (!(r > 0) || !std::isfinite(r)) return f;
    f.ok = true;
    f.centre = c + mean;
    f.radius = r;
    circleErrors(pts, f);
    return f;
}

std::vector<Vec2> resample(const std::vector<Vec2>& pts, double spacing) {
    if (pts.size() < 2 || spacing <= 0) return pts;
    std::vector<Vec2> out{pts.front()};
    double carry = 0;  // distance travelled since the last output point
    for (std::size_t i = 1; i < pts.size(); ++i) {
        Vec2 a = pts[i - 1];
        const Vec2 b = pts[i];
        double segLen = distance(a, b);
        while (carry + segLen >= spacing) {
            const double t = (spacing - carry) / segLen;
            a = lerp(a, b, t);
            out.push_back(a);
            segLen = distance(a, b);
            carry = 0;
        }
        carry += segLen;
    }
    if (distance(out.back(), pts.back()) > spacing * 0.25) out.push_back(pts.back());
    else out.back() = pts.back();
    return out;
}

std::vector<std::size_t> findCorners(const std::vector<Vec2>& p, double cornerAngleDeg) {
    const std::size_t n = p.size();
    std::vector<std::size_t> corners{0};
    constexpr std::size_t w = 3;
    if (n > 2 * w + 1) {
        std::vector<double> straw(n, 0.0);
        std::vector<double> sorted;
        for (std::size_t i = w; i + w < n; ++i) {
            straw[i] = distance(p[i - w], p[i + w]);
            sorted.push_back(straw[i]);
        }
        std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() / 2), sorted.end());
        const double threshold = sorted[sorted.size() / 2] * 0.95;
        const double cosLimit = std::cos(cornerAngleDeg * kDeg);
        for (std::size_t i = w; i + w < n; ++i) {
            if (straw[i] >= threshold) continue;
            // Local minimum of the straw lengths.
            std::size_t best = i;
            while (i + 1 + w < n && straw[i + 1] < threshold) {
                ++i;
                if (straw[i] < straw[best]) best = i;
            }
            const Vec2 din = normalized(p[best] - p[best - w]);
            const Vec2 dout = normalized(p[best + w] - p[best]);
            if (dot(din, dout) < cosLimit) corners.push_back(best);
        }
    }
    if (n > 1) corners.push_back(n - 1);
    return corners;
}

StrokeFit fitStroke(const Stroke& stroke, const FitOptions& opts) {
    StrokeFit result;
    std::vector<Vec2> raw;
    raw.reserve(stroke.points.size());
    for (const auto& sp : stroke.points) raw.push_back(sp.pos);
    const Rect box = stroke.bounds();
    const double size = std::hypot(box.width(), box.height());
    if (raw.size() < 2 || size < 3.0 * opts.jitterMm) return result;  // a dot

    const double spacing = std::max(size / 60.0, opts.jitterMm * 0.5);
    std::vector<Vec2> pts = resample(raw, spacing);
    if (pts.size() < 3) {
        result.primitives.push_back(Primitive::line(raw.front(), raw.back()));
        return result;
    }

    std::vector<Vec2> head, tail;
    const bool closedPath = extractLoop(pts, std::max(3.0 * opts.jitterMm, opts.closeGapFraction * size), &head, &tail);
    if (closedPath && distance(pts.front(), pts.back()) > 1e-9) pts.push_back(pts.front());
    // A lead-in or run-out longer than a hook is ink too, unless it only goes
    // round the loop again (an overlap): fitted on its own and kept.
    std::vector<Primitive> extra;
    if (closedPath) {
        const std::vector<Vec2> loopPts = pts;
        for (const std::vector<Vec2>* t : {&head, &tail}) {
            // A lead-in up to a fifth of the loop is part of drawing a circle.
            if (t->size() < 2 || pathLength(*t) <= std::max({opts.maxHookMm, 4.0 * opts.jitterMm, 0.25 * pathLength(loopPts)}))
                continue;
            double off = 0;  // how far it strays from the loop
            for (Vec2 q : *t) {
                double best = 1e300;
                for (std::size_t i = 0; i + 1 < loopPts.size(); ++i)
                    best = std::min(best, distancePointSegment(q, loopPts[i], loopPts[i + 1]));
                off = std::max(off, best);
            }
            if (off <= std::max(2.0 * opts.jitterMm, 0.15 * size)) continue;  // an overlap, on the loop
            Stroke part;
            part.id = stroke.id;
            part.construction = stroke.construction;
            for (Vec2 q : *t) {
                StrokePoint sp;
                sp.pos = q;
                part.points.push_back(sp);
            }
            FitOptions open = opts;
            open.closeGapFraction = 0;  // a tail is never closed
            const StrokeFit tf = fitStroke(part, open);
            extra.insert(extra.end(), tf.primitives.begin(), tf.primitives.end());
        }
    }
    auto finish = [&](StrokeFit& r) {
        for (auto& p : extra) {
            p.source = stroke.id;
            p.construction = stroke.construction;
            r.primitives.push_back(p);
        }
        return r;
    };

    // A whole circle: a closed loop with no sharp turns that a circle fits
    // roughly. Hand-drawn circles come out lopsided, so this is generous.
    if (closedPath && pts.size() >= 8) {
        const CircleFit cf = fitCircle(pts);
        if (cf.ok && cf.rms <= opts.circleRmsFraction * cf.radius &&
            std::fabs(sweptAngle(pts, cf.centre)) >= 300 * kDeg &&
            sharpTurns(pts, 0.15 * cf.radius, opts.sharpTurnDeg) <= 1) {
            Primitive c = Primitive::circle(cf.centre, cf.radius);
            c.source = stroke.id;
            result.primitives.push_back(c);
            result.closed = true;
            return finish(result);
        }
    }

    std::vector<std::size_t> corners = findCorners(pts, opts.cornerAngleDeg);
    if (closedPath && corners.size() > 2) {
        // Start a closed shape at a real corner, so no primitive is cut in two
        // where the pen happened to start.
        const std::size_t c0 = corners[1];
        std::vector<Vec2> rotated(pts.begin() + static_cast<std::ptrdiff_t>(c0), pts.end() - 1);
        rotated.insert(rotated.end(), pts.begin(), pts.begin() + static_cast<std::ptrdiff_t>(c0) + 1);
        pts = std::move(rotated);
        corners = findCorners(pts, opts.cornerAngleDeg);
    }
    if (!closedPath) dropEndSpurs(pts, corners, opts);

    Fitter fitter(pts, opts);
    std::vector<Piece> pieces;
    for (std::size_t i = 0; i + 1 < corners.size(); ++i) {
        std::size_t a = corners[i], b = corners[i + 1];
        a += fitter.hookTrim(a, b, true);
        b -= fitter.hookTrim(a, b, false);
        fitter.segmentRun(a, b, static_cast<int>(i), pieces);
    }
    fitter.splitBends(pieces);
    fitter.mergeLines(pieces);
    fitter.recoverFillets(pieces);
    fitter.mergeIntoArcs(pieces);
    fitter.refineBoundaries(pieces);
    fitter.mergeArcs(pieces);
    fitter.dropScraps(pieces, size, closedPath);
    fitter.refineLines(pieces);

    // A closed loop that came out as arcs only is a lopsided circle.
    if (closedPath && !pieces.empty() &&
        std::all_of(pieces.begin(), pieces.end(), [](const Piece& p) { return p.prim.kind == PrimitiveKind::Arc; })) {
        const CircleFit cf = fitCircle(pts);
        if (cf.ok) {
            Primitive c = Primitive::circle(cf.centre, cf.radius);
            c.source = stroke.id;
            result.primitives.push_back(c);
            result.closed = true;
            return finish(result);
        }
    }

    for (std::size_t i = 0; i + 1 < pieces.size(); ++i) fitter.join(pieces[i], pieces[i + 1]);
    if (closedPath && pieces.size() >= 2) {
        fitter.join(pieces.back(), pieces.front());
        fitter.mergeAcrossStart(pieces);
        result.closed = pieces.size() >= 2;
        if (pieces.size() == 1 && pieces[0].prim.kind == PrimitiveKind::Arc) {
            pieces[0].prim = Primitive::circle(pieces[0].prim.centre, pieces[0].prim.radius);
            result.closed = true;
        }
    }
    for (auto& p : pieces) {
        p.prim.source = stroke.id;
        p.prim.construction = stroke.construction;
        result.primitives.push_back(p.prim);
    }
    return finish(result);
}

}  // namespace pensketch
