// Turns a stream of PenEvents into document edits: drawing strokes, erasing,
// and palm rejection. This is the "application" side of pen input; the
// platform layer only feeds it events and draws what it reports.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/continuation.h"
#include "pensketch/document.h"
#include "pensketch/edit.h"
#include "pensketch/fitting.h"
#include "pensketch/pen_event.h"
#include "pensketch/pressure.h"
#include "pensketch/sketch_join.h"
#include "pensketch/undo.h"

namespace pensketch {

// Live state of the pen, for the on-screen readout.
struct PenState {
    bool inRange = false;
    bool inContact = false;
    PointerKind kind = PointerKind::Pen;
    Vec2 pos;
    double pressure = 0.0;
    double tiltX = 0.0;
    double tiltY = 0.0;
    bool hasPressure = false;
    bool hasTilt = false;
    bool eraser = false;
    std::uint32_t buttons = 0;
};

// Bits returned by InkController::takeChanges().
enum InkChange : unsigned {
    kChangeNone = 0,
    kChangeActiveStroke = 1u << 0,  // the stroke being drawn changed
    kChangeDocument = 1u << 1,      // committed strokes changed
    kChangePenState = 1u << 2,      // readout values changed
    kChangeEraser = 1u << 3,        // eraser cursor moved or appeared/disappeared
    kChangeSelection = 1u << 4,     // selection or lasso changed
    kChangeSuggestions = 1u << 5,   // constraint suggestions appeared, changed or went
};

enum class Tool : std::uint8_t {
    Draw,    // the pen draws ink
    Select,  // the pen draws a lasso; a tap picks one stroke
    Erase,   // the pen (or a finger, or the mouse) erases, as the eraser end does
};

// A constraint the app thinks you meant, waiting for you to accept or reject.
struct Suggestion {
    Constraint constraint;
    bool accepted = true;  // tap its label to flip
};

class InkController {
public:
    InkController(Document& doc, UndoStack& undo) : doc_(doc), undo_(undo) {}

    // Settings (safe to change between strokes).
    StrokeStyle style;
    PressureCurve curve;
    double eraserRadiusMm = 2.0;
    bool touchDraws = false;  // fingers draw only when this is on and no pen is near
    FitOptions fit;           // the app scales jitterMm by the zoom
    InferOptions infer;
    JoinOptions join;         // jitterMm is taken from fit
    double tapMaxMm = 1.0;      // a stroke shorter than this is a tap
    double labelRadiusMm = 2.5; // size of suggestion labels (document mm), for placing them apart
    double tapRadiusMm = 0.0;   // how near a tap must be to a label; 0 means 1.3 x labelRadiusMm
    // Auto join: a stroke started or ended on a line or arc end is fitted when
    // the pen lifts and joined there (straight on, tangent or corner). The app
    // sets join snapping (cont.snapMm) from millimetres on the glass.
    bool autoJoin = true;
    ContinueOptions cont;

    Tool tool() const { return tool_; }
    void setTool(Tool t);

    void handle(const PenEvent& e);
    void handle(const std::vector<PenEvent>& events) {
        for (const auto& e : events) handle(e);
    }

    // Abandons the stroke in progress (keeps an eraser pass done so far).
    void cancel();

    // Edits that must not overlap a stroke in progress.
    bool undo();
    bool redo();
    void clear();

    // ---- Selection ----
    const std::vector<StrokeId>& selection() const { return selection_; }
    bool isSelected(StrokeId id) const;
    void clearSelection();
    void selectAll();
    // The lasso being drawn (document mm), empty when none.
    const std::vector<Vec2>& lasso() const { return lasso_; }

    // ---- Editing geometry (Select tool) ----
    // In the Select tool, line and arc ends (and the selected piece's middle,
    // centre and rim) are handles: drag one and the shape follows, its
    // constraints re-solved as you go; one undo step per drag. A tap selects
    // a piece (or a stroke, as before); a tap on an accepted constraint's
    // label deletes that constraint.
    double handleRadiusMm = 2.0;           // how near a handle must be (the app sets ~3.5 mm on the glass)
    bool constraintLabelsShown = false;    // the app says when accepted-constraint labels are drawn
    double constraintLabelOffsetMm = 2.0;  // where they are drawn, beside their anchor
    double constraintLabelRadiusMm = 2.0;  // how near a tap must be
    PrimitiveId selectedPrimitive() const { return selectedPrimitive_; }
    // Snapping while dragging handles (to ends, centres, middles, lining up,
    // and onto curves); within cont.snapMm. Holding the pen's barrel button
    // suspends it for that drag. A point snapped onto a point is joined there
    // when the drag ends (a centre onto a centre is made concentric).
    bool snapDrag = true;
    std::optional<Snap> dragSnap() const;
    // A spline's control point picked by tapping (or dragging) it, or -1.
    int activeControl() const { return activeControl_; }
    bool canDeleteControlPoint() const;
    bool deleteControlPoint();       // the active one; one undo step
    bool addControlPoint();          // to the selected spline, keeping its shape
    void selectPrimitive(PrimitiveId id);
    std::vector<Handle> handles() const;   // to draw; empty outside the Select tool
    bool dragging() const { return mode_ == Mode::Dragging; }
    bool handleAt(Vec2 p) const;           // a drag would start here
    bool tappableAt(Vec2 p) const;         // a tap would do something here
    // What a tap at p does: switches a suggestion label; in the Select tool,
    // deletes an accepted constraint's label, selects a piece, or (as before)
    // selects a stroke. Returns true if it did something.
    bool tapAt(Vec2 p);
    // Edits on the selected piece; each is one undo step.
    bool deleteSelectedPrimitive();  // a stroke left with no geometry goes too
    bool mergeSelected();            // with the collinear line / co-circular arc it meets
    bool canMergeSelected() const;
    bool toggleSelectedLineArc();    // follows the stroke's ink when turning a line into an arc
    // What the selected piece is, and what it would become next: open pieces
    // go Line -> Arc -> Spline -> None, closed ones Circle -> Spline -> None
    // (None takes the fit away and leaves the ink). A tap on the selected
    // piece steps it on; the bar and the menu do too.
    ShapeKind nextShapeOfSelected() const;
    bool cycleSelectedShape();
    bool setSelectedShape(ShapeKind k);
    // Several pieces lassoed together (two or more), e.g. a freeform curve
    // Clean up split into arcs and lines: turn them into one spline.
    const std::vector<PrimitiveId>& selectedPieces() const { return selectedPieces_; }
    bool canConvertToSpline() const;
    bool convertSelectedToSpline();
    int removeSelectedConstraints(); // all but its joins
    bool deleteConstraint(ConstraintId id);

    // ---- Ink to geometry ----
    // Fits the selected strokes (or, with nothing selected, every stroke not
    // yet fitted) to lines, arcs and circles, replacing any geometry they had.
    // Joins within a stroke, and ends of different strokes that meet or
    // nearly meet (moved together), become constraints straight away; other likely
    // constraints become suggestions. One undo step. Returns primitives made.
    int cleanUp();
    const std::vector<Suggestion>& suggestions() const { return suggestions_; }
    // Where each suggestion's label goes (document mm), spread so they don't overlap.
    std::vector<Vec2> suggestionLabels() const;
    // The suggestion whose label (or its touch target) is under p, if any.
    std::optional<std::size_t> suggestionAt(Vec2 p) const;
    // Flips the suggestion whose label is under p. Returns true if one was hit.
    bool toggleSuggestionAt(Vec2 p);
    void setAllSuggestions(bool accepted);
    // Adds the accepted suggestions as constraints and adjusts the geometry so
    // they hold. One undo step. Returns how many were added.
    int acceptSuggestions();
    void dismissSuggestions();
    // Result of the last constraint solve (after acceptSuggestions).
    const SolveResult& lastSolve() const { return lastSolve_; }

    // What accepting the suggestions that are switched on would give, for
    // showing before you accept: the primitives those constraints touch,
    // solved on a copy (the document is not changed). Empty when there are
    // no suggestions or none is on. Worked out when first asked for after a
    // change (clean up, a label switched, accept, reject, undo) and kept.
    struct Preview {
        std::vector<Primitive> geometry;
        SolveResult solve;
    };
    const Preview& preview() const;

    // Ends of lines and arcs the pen would join (for a ring on screen): the
    // one the stroke being drawn started on, and the one under the pen tip.
    std::vector<Vec2> snapTargets() const;
    // How the last stroke joined, if it was auto-joined (for the readout).
    const std::optional<Continuation>& lastJoin() const { return lastJoin_; }

    // The stroke being drawn, or null.
    const Stroke* activeStroke() const { return mode_ == Mode::Drawing ? &active_ : nullptr; }
    bool erasing() const { return mode_ == Mode::Erasing; }
    // Where to show the eraser cursor (while erasing, or hovering with the eraser end).
    std::optional<Vec2> eraserCursor() const;

    const PenState& penState() const { return state_; }
    bool penInRange() const { return penInRange_; }

    // Returns the InkChange bits accumulated since the last call, and resets them.
    unsigned takeChanges() {
        const unsigned c = changes_;
        changes_ = kChangeNone;
        return c;
    }

private:
    enum class Mode { Idle, Drawing, Erasing, Lassoing, Dragging };

    void updateState(const PenEvent& e, bool contact);
    void begin(const PenEvent& e);
    void extend(const PenEvent& e);
    void finish();
    void abort();
    void eraseAlong(Vec2 a, Vec2 b);
    StrokePoint toPoint(const PenEvent& e) const;
    void finishLasso();
    bool autoJoinStroke();  // fits and joins active_; true if it did (one undo step)
    void commitGeometry(const char* name, std::vector<Primitive> g, std::vector<Constraint> c);
    std::vector<Vec2> inkOf(const Primitive& p) const;
    void dropStaleState();  // after edits: forget selection/suggestions that no longer exist

    Document& doc_;
    UndoStack& undo_;

    Mode mode_ = Mode::Idle;
    std::uint32_t activePointer_ = 0;
    PointerKind activeKind_ = PointerKind::Pen;
    double strokeStartMs_ = 0.0;
    Stroke active_;
    Vec2 lastErasePos_;
    std::vector<Document::Removed> erased_;

    Tool tool_ = Tool::Draw;
    std::vector<StrokeId> selection_;
    std::vector<Vec2> lasso_;
    std::vector<Suggestion> suggestions_;
    SolveResult lastSolve_;
    std::optional<Continuation> lastJoin_;
    PrimitiveId selectedPrimitive_ = 0;
    int activeControl_ = -1;
    std::vector<PrimitiveId> selectedPieces_;  // a lassoed group (two or more)
    std::vector<Vec2> inkOfAll(const std::vector<PrimitiveId>& ids) const;
    std::optional<DragSession> drag_;
    std::vector<Primitive> dragBeforeG_;
    std::vector<Constraint> dragBeforeC_;
    // The preview and what it was worked out for.
    mutable Preview preview_;
    mutable std::uint64_t previewRevision_ = ~0ull;
    mutable std::vector<std::pair<Constraint, bool>> previewFor_;

    bool penInRange_ = false;
    PenState state_;
    unsigned changes_ = kChangeNone;
};

}  // namespace pensketch
