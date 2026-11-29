// Editing fitted geometry: handles to drag, a drag session that re-solves
// the shape's constraints live, and one-shot edits (delete a piece, merge it
// with its neighbour, turn a line into an arc and back, drop constraints).
// Pure functions on geometry and constraint lists; the ink controller turns
// them into undo steps.
#pragma once

#include <array>
#include <string>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/primitive.h"

namespace pensketch {

enum class HandleKind : std::uint8_t {
    Start,   // line or arc end (corners are ends of two pieces)
    End,
    Middle,  // line: move it; arc: change its radius keeping its ends
    Centre,  // circle: move it
    Rim,     // circle: change its radius
    Control, // spline: one of its control points (index)
};

struct Handle {
    PrimitiveId id = 0;
    HandleKind kind = HandleKind::Start;
    Vec2 pos;
    int index = -1;  // Control: which control point
};

// All handles of one primitive.
std::vector<Handle> handlesOf(const Primitive& p);
// The handles to show: ends of every line and arc, plus the middle, centre
// and rim handles of the selected primitive (0 for none).
std::vector<Handle> visibleHandles(const std::vector<Primitive>& geometry, PrimitiveId selected);
// The nearest visible handle within radius of p.
std::optional<Handle> hitHandle(const std::vector<Primitive>& geometry, Vec2 p, double radius, PrimitiveId selected);
// The primitive nearest p within radius.
std::optional<PrimitiveId> hitPrimitive(const std::vector<Primitive>& geometry, Vec2 p, double radius);

// The constraints of the shape `id` belongs to: those linked to it through
// any chain of constraints. Solving only these keeps a drag quick.
std::vector<Constraint> shapeConstraints(const std::vector<Constraint>& constraints, PrimitiveId id);

// ---- Snapping while dragging ----
// What a dragged point can snap to, best first: key points (ends, centres,
// line middles), then lining up horizontally or vertically with a key point
// (a guide line), then a point on a line or curve.
enum class SnapKind : std::uint8_t {
    End, Centre, Midpoint, Align, OnCurve,
    // Shape snaps: the dragged piece takes up a relation to another (added as
    // a constraint when the drag ends).
    Horizontal, Vertical,     // a line's end: the line level or upright
    Parallel, Perpendicular,  // a line's end: the line parallel / square to line `id`
    Tangent,                  // a line touching arc/circle `id`, or an arc/circle touching line or round `id`
    EqualLength, EqualRadius  // the same length / radius as `id`
};

struct Snap {
    SnapKind kind = SnapKind::End;
    Vec2 pos;                  // where the point goes
    PrimitiveId id = 0;        // the piece snapped to (End, Centre, Midpoint, OnCurve; the other piece of a shape snap)
    PointRef ref = PointRef::Start;  // which of its points (End, Centre, Midpoint)
    // Align: the key points it lines up with (guides run from them to pos).
    std::optional<Vec2> alignX;  // same x (a vertical guide)
    std::optional<Vec2> alignY;  // same y (a horizontal guide)
    // Shape snaps:
    int variant = 0;             // Tangent between arcs/circles: 1 = inside
    SnapKind kind2 = SnapKind::End;  // a second relation at the same time (EqualLength with a direction)
    PrimitiveId id2 = 0;             // its other piece (0: none)
    std::vector<std::array<Vec2, 2>> guides;           // dashed guides to draw (document mm)
    std::vector<std::pair<Vec2, std::string>> marks;   // labels to draw ("=", the tangent sign...)
    bool isPoint() const { return kind == SnapKind::End || kind == SnapKind::Centre || kind == SnapKind::Midpoint; }
};

// Shape snaps for a drag: what is being dragged, and the best relation to
// another piece within radius of the pointer.
enum class DragWhat : std::uint8_t {
    LineEnd,      // an end of `self` (a line); `fixed` is its other end
    RoundCentre,  // the centre of `self` (an arc or circle), radius kept
    RoundRim      // the radius of `self`, centre `fixed`
};
std::optional<Snap> findShapeSnap(const std::vector<Primitive>& geometry, const Primitive& self, DragWhat what,
                                  Vec2 fixed, Vec2 target, double radius, const std::set<PrimitiveId>& exclude);

// The best snap for a point at p within radius, ignoring the primitives in
// `exclude` (the dragged piece and the pieces joined to it).
std::optional<Snap> findSnap(const std::vector<Primitive>& geometry, Vec2 p, double radius,
                             const std::set<PrimitiveId>& exclude);

// A drag of one handle. Each move puts the handle where the pointer is and
// re-solves the shape around it (the handle is pinned; constraints hold).
class DragSession {
public:
    // `grab` is where the pointer went down; the handle keeps its offset from it.
    DragSession(std::vector<Primitive> geometry, const std::vector<Constraint>& constraints, Handle handle, Vec2 grab);
    void moveTo(Vec2 pointer, int maxIterations = 20);
    // A last, fuller solve at the final position.
    SolveResult finish();
    const std::vector<Primitive>& geometry() const { return g_; }
    const SolveResult& lastSolve() const { return solve_; }
    bool moved() const { return moved_; }
    const Handle& handle() const { return h_; }

    // Snapping (off until a radius is given). Ends, centres and control points
    // snap themselves; a line moved by its middle snaps whichever end is
    // nearer a target; a circle moved by its centre snaps its centre.
    void setSnap(double radiusMm, bool enabled) {
        snapRadius_ = radiusMm;
        snapOn_ = enabled;
    }
    const std::optional<Snap>& snap() const { return snap_; }
    // The join the last snap means, to add when the drag ends: point on point
    // is coincident (a centre on a centre is concentric). Aligning and
    // landing on a curve only position the point.
    std::optional<Constraint> snapConstraint() const;
    // Everything the last snap means: the join, or the shape relations
    // (horizontal, parallel, tangent, equal...). Ids are 0.
    std::vector<Constraint> snapConstraints() const;

private:
    void apply(Vec2 target, int maxIterations);
    Vec2 snapped(Vec2 target);  // target moved by the best snap (sets snap_)

    std::vector<Primitive> g_;
    std::vector<Constraint> shape_;
    Handle h_;
    Vec2 offset_;
    Vec2 last_;
    bool moved_ = false;
    SolveResult solve_;
    std::set<PrimitiveId> exclude_;  // never snap to these
    double snapRadius_ = 0;
    bool snapOn_ = false;
    std::optional<Snap> snap_;
    PointRef snapRef_ = PointRef::Start;  // which point of the dragged piece snapped
};

// ---- One-shot edits. Each returns false (and changes nothing) if it can't. ----

// Removes the primitive and every constraint on it.
bool removePrimitive(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints, PrimitiveId id);

// Joins the primitive with a neighbour it meets end to end when they are one
// line (collinear) or one circle (co-circular arcs). The result keeps id's
// identity and also stands for the neighbour's stroke(s); constraints on the
// outer ends and on the whole pieces carry over. Returns the merged id.
std::optional<PrimitiveId> mergeWithNeighbour(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints,
                                              PrimitiveId id);
// The neighbour mergeWithNeighbour would use, if any (for greying the button).
std::optional<PrimitiveId> mergeCandidate(const std::vector<Primitive>& geometry,
                                          const std::vector<Constraint>& constraints, PrimitiveId id);

// A line becomes an arc between the same ends, bowed to follow `ink` (the
// stroke's points near it) or, with no usable ink, a gentle bow; an arc
// becomes a line. Constraints that no longer make sense (horizontal on an
// arc, tangent on two lines, ...) are dropped; joins are kept.
bool toggleLineArc(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints, PrimitiveId id,
                   const std::vector<Vec2>& ink);

// ---- Changing what a piece is ----
// What a piece can be: an open piece is a line, an arc or a spline; a closed
// one a circle or a closed spline; and either can be "none" (the fit is
// removed and the ink is left as it was).
enum class ShapeKind : std::uint8_t { Line, Arc, Circle, Spline, None };
const char* shapeName(ShapeKind k);  // "Line", "Arc", ...
std::vector<ShapeKind> shapeOptions(const Primitive& p);
ShapeKind shapeOf(const Primitive& p);
ShapeKind nextShape(const Primitive& p);  // the next option, wrapping round
// Makes the piece that kind, between the same ends (joins kept). A spline is
// fitted to `ink` (the stroke's points near the piece; the piece's own shape
// if the ink is too thin), held tangent where the piece had a tangent join.
// Constraints that no longer make sense are dropped. None removes the piece.
bool setShape(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints, PrimitiveId id,
              ShapeKind kind, const std::vector<Vec2>& ink, double tolMm = 0.35);

// Several pieces joined end to end (a chain, in any order and direction)
// become one spline through their shape (or their ink), joined to the rest
// where the chain was, and closed if the chain was. Keeps the first piece's
// id; the others go. Returns the new spline's id.
std::optional<PrimitiveId> chainToSpline(std::vector<Primitive>& geometry, std::vector<Constraint>& constraints,
                                         const std::vector<PrimitiveId>& ids, const std::vector<Vec2>& ink,
                                         double tolMm = 0.35);
// True when the pieces form one chain chainToSpline can use.
bool isChain(const std::vector<Primitive>& geometry, const std::vector<Constraint>& constraints,
             const std::vector<PrimitiveId>& ids);

// ---- Spline control points ----
// Removes control point `index` and re-fits the curve with one fewer, keeping
// its ends and end directions (so joins and tangents hold). An open spline's
// end points (its joins) can't be removed, and a spline keeps at least 4.
bool removeControlPoint(std::vector<Primitive>& geometry, PrimitiveId id, int index);
// Re-fits with one more control point, keeping the shape (to within a
// hundredth of a millimetre or so) and the ends.
bool addControlPoint(std::vector<Primitive>& geometry, PrimitiveId id);
bool canRemoveControlPoint(const Primitive& p, int index);

// Removes the constraints on a primitive except its joins (coincident).
int removeConstraintsOn(std::vector<Constraint>& constraints, PrimitiveId id);
bool removeConstraint(std::vector<Constraint>& constraints, ConstraintId id);

// Where an accepted constraint's label is drawn (document mm): beside its
// anchor by `offsetMm` in x and y. Coincident constraints have no label.
Vec2 constraintLabelPos(const std::vector<Primitive>& geometry, const Constraint& c, double offsetMm);
// Labels that would sit on top of each other (parallel and equal on the same
// two lines, say) moved along, `spacing` apart, in order.
std::vector<Vec2> spreadLabels(std::vector<Vec2> positions, double spacing);
std::optional<ConstraintId> hitConstraintLabel(const std::vector<Primitive>& geometry,
                                               const std::vector<Constraint>& constraints, Vec2 p,
                                               double offsetMm, double radiusMm);

// ---- Mirror ----
Vec2 mirrorAcross(Vec2 p, const Primitive& axis);
struct MirrorResult {
    std::vector<Primitive> geometry;     // the old geometry plus the copies
    std::vector<Constraint> constraints; // plus the copies' constraints and the ties (ids 0)
    std::map<PrimitiveId, PrimitiveId> copies;  // original -> its mirror image
};
// Copies the pieces `ids` mirrored across line `axisId` (arcs run the other
// way, spline control points mirrored, construction kept), with the joins and
// the mirror-proof constraints among them, and ties each copy to its original:
// ends and circle centres symmetric about the line, the same radius for arcs
// and circles. A point on the line (within onAxisMm) isn't copied apart: the
// copy meets the original there and the point stays on the line. A line along
// the mirror line, or a circle centred on it, isn't copied. Copies have no
// source stroke. Nothing if the axis isn't a line or nothing would be copied.
std::optional<MirrorResult> mirrorPieces(const std::vector<Primitive>& geometry,
                                         const std::vector<Constraint>& constraints,
                                         const std::vector<PrimitiveId>& ids, PrimitiveId axisId,
                                         const std::function<PrimitiveId()>& newId, double onAxisMm = 0.05);

}  // namespace pensketch
