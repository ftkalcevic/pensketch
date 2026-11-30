// Clean up must not throw ink away: every part of a stroke is covered by a
// fitted piece, except a genuine short hook or flick where the pen landed or
// lifted. (Found by Frank's S-shaped stroke: its straight start was dropped.)
#include <cmath>

#include "pensketch/fitting.h"
#include "pensketch/sketch_io.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;

namespace {

// How far the ink (beyond `hookMm` from either end, along the stroke) gets
// from the fitted pieces. 0 when all of it is covered.
double worstUncovered(const Stroke& s, const StrokeFit& f, double hookMm) {
    std::vector<double> at(s.points.size(), 0.0);
    for (std::size_t i = 1; i < s.points.size(); ++i) at[i] = at[i - 1] + distance(s.points[i - 1].pos, s.points[i].pos);
    const double total = at.back();
    double worst = 0;
    for (std::size_t i = 0; i < s.points.size(); ++i) {
        if (at[i] < hookMm || total - at[i] < hookMm) continue;
        double best = 1e9;
        for (const auto& p : f.primitives) best = std::min(best, distanceTo(p, s.points[i].pos));
        worst = std::max(worst, best);
    }
    return worst;
}

void expectCovered(const char* what, const Stroke& s, double tolMm = 1.0, double hookMm = 3.0) {
    const StrokeFit f = fitStroke(s, FitOptions{});
    const double w = worstUncovered(s, f, hookMm);
    if (w > tolMm) {
        std::cerr << "  " << what << ": ink up to " << w << " mm from the fit; pieces:";
        for (const auto& p : f.primitives) std::cerr << " [" << static_cast<int>(p.kind) << " " << p.a.x << "," << p.a.y << " -> " << p.b.x << "," << p.b.y << "]";
        std::cerr << std::endl;
    }
    CHECK(w <= tolMm);
}

}  // namespace

TEST(FitCoverage, StraightStartBeforeAnSCurve) {
    // Frank's case: a straight start, then a half circle that curls back
    // under it, another the other way, and a straight end.
    for (double wob : {0.0, 0.15}) {
        PathBuilder b({10, 60}, wob, 0.5);
        b.lineTo({30, 60}).arc({30, 50}, 180).arc({30, 30}, -180).lineTo({5, 20});
        expectCovered("S with a straight start", b.stroke(), 1.5);  // arcs may sit up to a tenth of their radius off
    }
    // Just the straight start and one curl back under it.
    PathBuilder c({10, 60}, 0.0, 0.5);
    c.lineTo({30, 60}).arc({30, 50}, 180);
    expectCovered("straight start, curl back", c.stroke());
    // The same, drawn the other way round (curl first, straight end).
    PathBuilder d({30, 40}, 0.0, 0.5);
    d.arc({30, 50}, -180).lineTo({10, 60});
    expectCovered("curl, then straight end", d.stroke());
}

TEST(FitCoverage, CurlsAndHooksAtTheEnds) {
    // A curl at the start (a real one, a few mm across) then a long line.
    PathBuilder curl({20, 20}, 0.0, 0.3);
    curl.arc({17, 20}, 300).lineTo({70, 25});
    expectCovered("curl at the start", curl.stroke());
    // A long line with a tiny flick back at the end: the flick may go, the line may not.
    PathBuilder hook({0, 0}, 0.0, 0.5);
    hook.lineTo({50, 0}).lineTo({48.8, 1.0});
    const StrokeFit hf = fitStroke(hook.stroke(), FitOptions{});
    CHECK(worstUncovered(hook.stroke(), hf, 2.0) <= 1.0);
    CHECK_EQ(hf.primitives.size(), std::size_t(1));  // the flick itself is dropped
    // A hook at the end that is long enough to be meant: kept.
    PathBuilder longHook({0, 0}, 0.0, 0.5);
    longHook.lineTo({50, 0}).lineTo({40, 12});
    expectCovered("long hook at the end", longHook.stroke());
}

TEST(FitCoverage, OverlapsAndSpirals) {
    // A circle drawn round one and a quarter times: closed, and the overlap lies on it.
    PathBuilder overlap({40, 0}, 0.1, 0.5);
    overlap.arc({20, 0}, 450);
    expectCovered("circle with an overlap", overlap.stroke());
    // A spiral (radius shrinking): open, and all of it fitted.
    Stroke spiral;
    for (int i = 0; i <= 400; ++i) {
        const double a = 3 * kPi * i / 400;
        const double r = 25 - 4.0 * a;
        StrokePoint p;
        p.pos = {r * std::cos(a), r * std::sin(a)};
        p.timeMs = i * 4.0;
        spiral.points.push_back(p);
    }
    expectCovered("spiral", spiral, 1.2);
    // A lead-in line into a circle: the circle is the shape, but the lead-in is ink too.
    PathBuilder lead({0, 30}, 0.0, 0.5);
    lead.lineTo({20, 10}).arc({20, 0}, 360);
    expectCovered("line into a circle", lead.stroke());
}

TEST(FitCoverage, FranksSampleStrokesAreCovered) {
    // Every stroke in the real samples: no ink further from its fit than the fit's own tolerance,
    // apart from hooks at the ends (up to the hook length).
    for (const char* name : {"frank_sample2.json", "frank_rectangle.json", "frank_3d_samples.json", "frank_3d_samples2.json"}) {
        const Document d = loadFromFile(std::string(PENSKETCH_TEST_DATA) + "/" + name);
        int bad = 0;
        for (const auto& s : d.strokes()) {
            const StrokeFit f = fitStroke(s, FitOptions{});
            if (f.primitives.empty()) continue;  // a dot
            // A closed shape may start with a lead-in and end with an overlap
            // of up to a quarter of the loop (part of drawing a circle).
            double perimeter = 0;
            for (const auto& p : f.primitives) perimeter += length(p);
            const double hook = f.closed ? std::max(FitOptions{}.maxHookMm, 0.25 * perimeter) : FitOptions{}.maxHookMm;
            const double w = worstUncovered(s, f, hook);
            // A fit may bow away from wobbly ink (lines by up to an eighth of
            // their length, lopsided circles more); dropped ink is much further.
            const Rect bb = s.bounds();
            double tol = std::max(2.0, 0.12 * std::hypot(bb.width(), bb.height()));
            // Circles are believed even when drawn lopsided (up to a quarter of
            // the radius rms), so their worst point may be half a radius off.
            if (f.primitives.size() == 1 && f.primitives[0].kind == PrimitiveKind::Circle)
                tol = std::max(tol, 0.5 * f.primitives[0].radius);
            if (w > tol) {
                ++bad;
                std::cerr << "  " << name << " stroke " << s.id << ": ink " << w << " mm from its fit" << std::endl;
            }
        }
        CHECK_EQ(bad, 0);
    }
}
