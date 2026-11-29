// Drawing on from existing geometry: straight on, tangent, corner, and the
// pen-up auto join in the ink controller.
#include <cmath>

#include "pensketch/continuation.h"
#include "pensketch/ink_controller.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;

namespace {

std::vector<Primitive> oneLine(Vec2 a, Vec2 b) {
    Primitive p = Primitive::line(a, b);
    p.id = 1;
    p.source = 1;
    return {p};
}

struct Ids {
    PrimitiveId next = 100;
    std::function<PrimitiveId()> fn() {
        return [this] { return next++; };
    }
};

bool has(const Continuation& c, ConstraintType t) {
    for (const auto& k : c.constraints)
        if (k.type == t) return true;
    return false;
}

double angleDeg(Vec2 u, Vec2 v) {
    return std::acos(std::fmax(-1.0, std::fmin(1.0, dot(normalized(u), normalized(v))))) * 180.0 / kPi;
}

// Feeds a stroke to the ink controller as pen events.
void draw(InkController& ink, const Stroke& s, double& t) {
    for (std::size_t i = 0; i < s.points.size(); ++i) {
        PenEvent e;
        e.action = i == 0 ? PenAction::Down : i + 1 == s.points.size() ? PenAction::Up : PenAction::Move;
        e.kind = PointerKind::Pen;
        e.pointerId = 1;
        e.pos = s.points[i].pos;
        e.timeMs = (t += 4);
        e.pressure = 0.6;
        e.hasPressure = true;
        ink.handle(e);
    }
}

}  // namespace

TEST(Continuation, NearestEndRespectsSnapDistance) {
    const auto g = oneLine({0, 0}, {50, 0});
    auto e = nearestEnd(g, {51.5, 1.0}, 3.0);
    CHECK(e.has_value());
    CHECK_EQ(e->ref, PointRef::End);
    CHECK_NEAR(e->out.x, 1.0, 1e-12);  // carrying on past the end
    auto s = nearestEnd(g, {-1, 0.5}, 3.0);
    CHECK(s.has_value() && s->ref == PointRef::Start);
    CHECK_NEAR(s->out.x, -1.0, 1e-12);
    CHECK(!nearestEnd(g, {55, 0}, 3.0).has_value());
    CHECK(!nearestEnd(g, {25, 0.5}, 3.0).has_value());  // the middle of a line is not an end
}

TEST(Continuation, StraightOnFromALineIsCollinear) {
    const auto g = oneLine({0, 0}, {50, 0});
    Ids ids;
    const Stroke s = PathBuilder({51.0, 0.8}, 0.15).lineTo({90, 2.5}).stroke();  // 2.5 degrees off
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value());
    if (!c) return;
    CHECK(c->startJoin == JoinKind::Collinear);
    CHECK_EQ(c->primitives.size(), static_cast<std::size_t>(1));
    const Primitive& p = c->primitives[0];
    CHECK_EQ(p.kind, PrimitiveKind::Line);
    CHECK_NEAR(p.a.x, 50.0, 1e-9);
    CHECK_NEAR(p.a.y, 0.0, 1e-9);
    CHECK_NEAR(p.b.y, 0.0, 1e-9);  // exactly in line
    CHECK(p.b.x > 85.0);
    CHECK(has(*c, ConstraintType::Coincident));
    CHECK(has(*c, ConstraintType::Parallel));
    // Every constraint names real primitives (the new piece keeps its id).
    for (const auto& k : c->constraints) {
        CHECK(k.p1 == 1 || k.p1 == p.id);
        CHECK(k.p2 == 1 || k.p2 == p.id);
        CHECK(k.p2 != 0);
    }
}

TEST(Continuation, ClearAngleIsACorner) {
    const auto g = oneLine({0, 0}, {50, 0});
    Ids ids;
    const Stroke s = PathBuilder({50.6, -0.7}, 0.15).lineTo({52, 40}).stroke();
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value());
    if (!c) return;
    CHECK(c->startJoin == JoinKind::Corner);
    CHECK_NEAR(c->primitives[0].a.x, 50.0, 1e-9);  // pinned to the end
    CHECK_NEAR(c->primitives[0].a.y, 0.0, 1e-9);
    CHECK(has(*c, ConstraintType::Coincident));
    CHECK(!has(*c, ConstraintType::Parallel));
    CHECK(!has(*c, ConstraintType::Tangent));
}

TEST(Continuation, LineAtFifteenDegreesIsACornerNotAnExtension) {
    const auto g = oneLine({0, 0}, {50, 0});
    Ids ids;
    const double a = 15.0 * kPi / 180.0;
    const Stroke s = PathBuilder({50, 0}).lineTo(Vec2{50, 0} + Vec2{std::cos(a), std::sin(a)} * 40).stroke();
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value() && c->startJoin == JoinKind::Corner);
}

TEST(Continuation, CurveLeavingALineIsATangentArc) {
    const auto g = oneLine({0, 0}, {50, 0});
    Ids ids;
    // A quarter circle that leaves the line's end about 8 degrees off its direction,
    // with hand wobble.
    const double off = 8.0 * kPi / 180.0;
    const Vec2 start{50.5, 0.6};
    const Vec2 centre = start + Vec2{-std::sin(off), std::cos(off)} * 30.0;
    const Stroke s = PathBuilder(start, 0.25).arc(centre, 90).stroke();
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value());
    if (!c) return;
    CHECK(c->startJoin == JoinKind::Tangent);
    const Primitive& p = c->primitives[0];
    CHECK_EQ(p.kind, PrimitiveKind::Arc);
    CHECK_NEAR(p.a.x, 50.0, 1e-9);
    CHECK_NEAR(p.a.y, 0.0, 1e-9);
    CHECK(angleDeg(tangentAt(p, PointRef::Start), {1, 0}) < 1e-6);  // exactly tangent
    CHECK_NEAR(p.centre.x, 50.0, 1e-6);  // centre straight below the join
    // Held to the line's direction rather than the 8 degrees it was drawn at,
    // so a little tighter than drawn, but ending where the ink ended.
    CHECK_NEAR(p.radius, 30.0, 5.0);
    CHECK(distance(p.b, s.points.back().pos) < 3.0);
    CHECK(has(*c, ConstraintType::Tangent));
    CHECK(has(*c, ConstraintType::Coincident));
    // And the constraint holds as the solver sees it.
    std::vector<Primitive> all = g;
    all.insert(all.end(), c->primitives.begin(), c->primitives.end());
    for (const auto& k : c->constraints) CHECK(constraintError(all, k) < 1e-6);
}

TEST(Continuation, ArcOnFromAnArcIsTangent) {
    // An existing arc: quarter circle from (0,0) about (0,20), ending at (20,20) heading +y.
    Primitive arc = Primitive::arcThrough({0, 0}, Vec2{0, 20} + Vec2{std::cos(-kPi / 4), std::sin(-kPi / 4)} * 20.0, {20, 20});
    arc.id = 1;
    arc.source = 1;
    const std::vector<Primitive> g{arc};
    const Vec2 out = tangentAt(arc, PointRef::End);
    CHECK(angleDeg(out, {0, 1}) < 1e-6);
    // Continue with a reverse curve (an S bend) leaving the end in its direction.
    Ids ids;
    const Stroke s = PathBuilder({20.4, 20.3}, 0.2).arc({45, 20}, -90).stroke();
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value());
    if (!c) return;
    CHECK(c->startJoin == JoinKind::Tangent);
    const Primitive& p = c->primitives[0];
    CHECK_EQ(p.kind, PrimitiveKind::Arc);
    CHECK(angleDeg(tangentAt(p, PointRef::Start), out) < 1e-6);
    std::vector<Primitive> all = g;
    all.insert(all.end(), c->primitives.begin(), c->primitives.end());
    for (const auto& k : c->constraints) CHECK(constraintError(all, k) < 1e-6);
}

TEST(Continuation, StraightLineLeavingAnArcIsTangent) {
    Primitive arc = Primitive::arcThrough({0, 0}, Vec2{0, 20} + Vec2{std::cos(-kPi / 4), std::sin(-kPi / 4)} * 20.0, {20, 20});
    arc.id = 1;
    const std::vector<Primitive> g{arc};
    Ids ids;
    const Stroke s = PathBuilder({20.5, 20.5}, 0.15).lineTo({22, 60}).stroke();  // ~2 degrees off
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value());
    if (!c) return;
    CHECK(c->startJoin == JoinKind::Tangent);
    const Primitive& p = c->primitives[0];
    CHECK_EQ(p.kind, PrimitiveKind::Line);
    CHECK_NEAR(p.b.x, 20.0, 1e-9);  // runs straight down from the arc's end
}

TEST(Continuation, EndCanJoinToo) {
    // Two lines with a gap; a stroke bridging them joins both ends.
    std::vector<Primitive> g = oneLine({0, 0}, {30, 0});
    Primitive second = Primitive::line({30, 30}, {0, 30});
    second.id = 2;
    g.push_back(second);
    Ids ids;
    const Stroke s = PathBuilder({30.8, 0.5}, 0.15).lineTo({31.0, 29.3}).stroke();
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value());
    if (!c) return;
    CHECK(c->endJoined);
    CHECK_NEAR(c->primitives.back().b.x, 30.0, 1e-9);
    CHECK_NEAR(c->primitives.back().b.y, 30.0, 1e-9);
    std::size_t coincident = 0;
    for (const auto& k : c->constraints) coincident += k.type == ConstraintType::Coincident ? 1 : 0;
    CHECK_EQ(coincident, static_cast<std::size_t>(2));
}

TEST(Continuation, NothingNearbyStaysInk) {
    const auto g = oneLine({0, 0}, {50, 0});
    Ids ids;
    const Stroke s = PathBuilder({60, 10}).lineTo({90, 10}).stroke();
    CHECK(!continueStroke(g, s, ids.fn()).has_value());
    // Snap distance is what decides: 5 mm away joins with a 6 mm snap.
    ContinueOptions wide;
    wide.snapMm = 6;
    const Stroke t = PathBuilder({55, 0}).lineTo({90, 0}).stroke();
    CHECK(!continueStroke(g, t, ids.fn()).has_value());
    CHECK(continueStroke(g, t, ids.fn(), wide).has_value());
}

TEST(Continuation, TangentArcThroughAPointIsExact) {
    const Primitive p = tangentArcThrough({0, 0}, {1, 0}, {20, 20});
    CHECK_EQ(p.kind, PrimitiveKind::Arc);
    CHECK_NEAR(p.centre.x, 0.0, 1e-9);
    CHECK_NEAR(p.centre.y, 20.0, 1e-9);
    CHECK_NEAR(p.b.x, 20.0, 1e-12);
    CHECK(angleDeg(tangentAt(p, PointRef::Start), {1, 0}) < 1e-9);
    const Primitive straight = tangentArcThrough({0, 0}, {1, 0}, {20, 0});
    CHECK_EQ(straight.kind, PrimitiveKind::Line);
}

// ---- Through the ink controller: pen down, draw, pen up ----

TEST(AutoJoin, PenUpJoinsAndUndoIsOneStep) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    double t = 0;
    draw(ink, PathBuilder({0, 0}, 0.1).lineTo({50, 0}).stroke(), t);
    CHECK(doc.geometry().empty());  // a first stroke near nothing stays ink
    ink.cleanUp();
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(1));
    const std::size_t consBefore = doc.constraints().size();

    draw(ink, PathBuilder({50.7, 0.6}, 0.1).lineTo({52, 35}).stroke(), t);
    CHECK_EQ(doc.size(), static_cast<std::size_t>(2));
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(2));  // fitted straight away
    CHECK(doc.isConverted(doc.strokes().back().id));
    CHECK(doc.constraints().size() > consBefore);
    CHECK(ink.lastJoin().has_value() && ink.lastJoin()->startJoin == JoinKind::Corner);

    CHECK(ink.undo());  // stroke and join go together
    CHECK_EQ(doc.size(), static_cast<std::size_t>(1));
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(1));
    CHECK_EQ(doc.constraints().size(), consBefore);
    CHECK(ink.redo());
    CHECK_EQ(doc.size(), static_cast<std::size_t>(2));
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(2));
    CHECK_EQ(doc.geometry().back().source, doc.strokes().back().id);
}

TEST(AutoJoin, OffLeavesInk) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    ink.autoJoin = false;
    double t = 0;
    draw(ink, PathBuilder({0, 0}).lineTo({50, 0}).stroke(), t);
    ink.cleanUp();
    draw(ink, PathBuilder({50.5, 0.5}).lineTo({52, 35}).stroke(), t);
    CHECK_EQ(doc.size(), static_cast<std::size_t>(2));
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(1));
    CHECK(!doc.isConverted(doc.strokes().back().id));
}

TEST(AutoJoin, SnapRingShowsOnlyNearAnEnd) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    double t = 0;
    draw(ink, PathBuilder({0, 0}).lineTo({50, 0}).stroke(), t);
    ink.cleanUp();
    PenEvent hover;
    hover.action = PenAction::Hover;
    hover.kind = PointerKind::Pen;
    hover.pointerId = 1;
    hover.pos = {51, 1};
    hover.timeMs = (t += 4);
    ink.handle(hover);
    auto rings = ink.snapTargets();
    CHECK_EQ(rings.size(), static_cast<std::size_t>(1));
    if (!rings.empty()) CHECK_NEAR(rings[0].x, 50.0, 1e-9);
    hover.pos = {25, 10};
    hover.timeMs = (t += 4);
    ink.handle(hover);
    CHECK(ink.snapTargets().empty());
    ink.autoJoin = false;
    hover.pos = {51, 1};
    ink.handle(hover);
    CHECK(ink.snapTargets().empty());
}

TEST(AutoJoin, HandDrawnLShapeThenRoundedReturn) {
    // Real-ink-like: a wobbly line, cleaned up, then drawn on in one go with a
    // curve that leaves the line's end smoothly and a straight run after it.
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    double t = 0;
    draw(ink, PathBuilder({10, 10}, 0.3).lineTo({70, 10.5}).stroke(), t);
    ink.cleanUp();
    CHECK_EQ(doc.geometry().size(), static_cast<std::size_t>(1));
    // From near the end, curve round 90 degrees (radius 15) and go straight down.
    const Stroke s = PathBuilder({70.8, 10.3}, 0.3).arc({70.8, 25.3}, 90).lineTo({55.8, 70}).stroke();
    draw(ink, s, t);
    CHECK(doc.geometry().size() >= 3);
    const auto& j = ink.lastJoin();
    CHECK(j.has_value() && j->startJoin == JoinKind::Tangent);
    bool tangent = false;
    for (const auto& k : doc.constraints()) tangent |= k.type == ConstraintType::Tangent;
    CHECK(tangent);
    for (const auto& k : doc.constraints()) CHECK(constraintError(doc.geometry(), k) < 1e-3);
}

TEST(Continuation, CurveArrivingSmoothlyAtAnEndIsTangentThere) {
    // A line from (40,0) to (80,0); a quarter circle drawn from free space that
    // runs into the line's start heading along it.
    const auto g = oneLine({40, 0}, {80, 0});
    Ids ids;
    const Stroke s = PathBuilder({0, 40}, 0.25).arc({40, 40}, 88).stroke();  // stops just short, slightly off
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value());
    if (!c) return;
    CHECK(!c->startJoin.has_value());
    CHECK(c->endJoined);
    CHECK(c->endTangent);
    const Primitive& p = c->primitives.back();
    CHECK_EQ(p.kind, PrimitiveKind::Arc);
    CHECK_NEAR(p.b.x, 40.0, 1e-9);
    CHECK_NEAR(p.b.y, 0.0, 1e-9);
    CHECK(angleDeg(tangentAt(p, PointRef::End), {1, 0}) < 1e-6);  // runs straight into the line
    for (const auto& k : c->constraints) CHECK(k.p2 != 0 && (k.p1 == p.id || k.p2 == p.id));
    std::vector<Primitive> all = g;
    all.insert(all.end(), c->primitives.begin(), c->primitives.end());
    for (const auto& k : c->constraints) CHECK(constraintError(all, k) < 1e-6);
}

TEST(Continuation, LineArrivingAtAClearAngleIsACornerAtTheEnd) {
    const auto g = oneLine({40, 0}, {80, 0});
    Ids ids;
    const Stroke s = PathBuilder({40, 40}, 0.2).lineTo({40.5, 0.6}).stroke();
    auto c = continueStroke(g, s, ids.fn());
    CHECK(c.has_value() && c->endJoined && !c->endTangent);
}
