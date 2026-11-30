// Turns a stream of PenEvents into document edits: drawing strokes, erasing,
// and palm rejection. This is the "application" side of pen input; the
// platform layer only feeds it events and draws what it reports.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/sketch3d.h"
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
    kChangeText = 1u << 6,          // handwriting being written as text, or its guesses, changed
};

enum class Tool : std::uint8_t {
    Draw,    // the pen draws ink
    Select,  // the pen draws a lasso; a tap picks one stroke
    Erase,   // the pen (or a finger, or the mouse) erases, as the eraser end does
    Text,    // the pen writes text (recognized after a pause); a tap places typed text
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
    // New strokes are construction strokes (their geometry is construction geometry).
    bool constructionMode = false;
    ContinueOptions cont;

    Tool tool() const { return tool_; }
    // The tool to show as current: Select while the pen hovers with its barrel
    // button held (the next touch will select), else tool().
    Tool shownTool() const { return barrelHeld_ && tool_ != Tool::Select ? Tool::Select : tool_; }
    // True while the Select tool is only on because of the barrel button (it
    // goes back to the previous tool when nothing is selected any more, or the
    // pen tip touches down on empty space).
    bool barrelSelecting() const { return barrelReturn_.has_value(); }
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
    // and onto curves); within cont.snapMm. A point snapped onto a point is joined there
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

    // ---- Ink straight to splines ----
    // Fits the selected strokes (or, with nothing selected, every stroke not
    // yet fitted) straight to splines, without lines and arcs first: one
    // spline per stroke, or one across strokes that meet end to end; closed
    // strokes give closed splines. Shown as a preview (pendingSplines) until
    // acceptPendingSplines (Enter) adds them, one undo step, replacing any
    // geometry those strokes had. Returns how many.
    int inkToSplines();
    const std::vector<Primitive>& pendingSplines() const { return pendingSplines_; }
    int acceptPendingSplines();
    // Clean up makes splines (inkToSplines) instead of lines and arcs.
    bool inkAsSpline = false;
    double splineJoinMm = 1.5;  // stroke ends this close are one spline
    int removeSelectedConstraints(); // all but its joins
    bool deleteConstraint(ConstraintId id);

    // ---- Text ----
    // In the Text tool the pen writes text: the strokes are held (not added
    // to the sketch) and, after a pause of textPauseMs (or "Done"), handed to
    // the recognizer. The handwriting stays on screen with the guesses until
    // one is picked; it then becomes a text item at the handwriting's place
    // and size, keeping the ink (so it can go back). A tap with nothing being
    // written asks the platform for a text box there (typing, the touch
    // keyboard); a tap on a text asks to edit it.
    TextRecognizer* recognizer = nullptr;
    double textPauseMs = 1000.0;
    // The style for new text: typed text uses all of it; written text takes
    // its height from the ink and the rest from here.
    TextStyle textStyle;
    double labelAttachMm = 12.0;  // a new text within this of a piece becomes its label
    // Call regularly (a timer) with the time on the same clock as pen events.
    // Returns true if it recognized the writing.
    bool tick(double nowMs);
    const std::vector<Stroke>& writing() const { return writing_; }
    bool writingPending() const { return !writing_.empty(); }
    bool writingRecognized() const { return recognized_; }
    const std::vector<std::string>& candidates() const { return candidates_; }
    void recognizeWriting();               // now ("Done")
    bool acceptWriting(std::size_t index);  // pick a guess: becomes a text item (one undo step)
    void writingToInk();                   // keep it as sketch ink instead
    void cancelWriting();
    bool lassoToText();                    // the selected strokes become writing to recognize
    // A request for a text box: where, and which text to edit (0 = new).
    struct TextEditRequest {
        Vec2 at;
        TextId edit = 0;
    };
    std::optional<TextEditRequest> takeTextEditRequest();
    TextId addText(Vec2 anchor, const std::string& text);  // typed; attaches to a nearby piece
    bool setTextString(TextId id, const std::string& text);  // empty deletes it
    bool deleteText(TextId id);
    // Every selected text: the one tapped, or those lassoed.
    std::vector<TextId> selectedTexts() const;
    // The Text controls: with text selected they change it (one undo step for
    // all of it); with none they set the style for new text. Returns true if
    // a text changed.
    bool applyTextStyle(const TextStyleChange& c);
    // What the controls show: the first selected text's style, or the style for new text.
    TextStyle currentTextStyle() const;
    // A change to one text (one undo step).
    bool setTextStyle(TextId id, const TextStyleChange& c);
    bool textToInk(TextId id);  // a written text goes back to the handwriting
    TextId selectedText() const { return selectedText_; }
    void selectText(TextId id);
    // Where a text is now (attached ones follow their piece), and its box.
    Vec2 textAnchor(const TextItem& t) const;
    Rect textBox(const TextItem& t) const;

    // ---- Dimensions ----
    // A selected line gets a length, an arc or circle a radius: the app asks
    // for the value (a request, like the text box), then setDimension makes
    // the geometry fit it through the constraint solver (one undo step), or
    // refuses if it can't be met with the other constraints. A dimension is
    // tapped to select it (then edit, delete or make it driven) and dragged
    // to move where it is drawn.
    double dimensionTextMm = 3.0;  // document mm; the app sets it from mm on the glass
    struct DimensionRequest {
        PrimitiveId piece = 0;
        ConstraintId existing = 0;  // 0: a new dimension
        double value = 0;           // to start the entry with
        bool radius = false;
        // Between two pieces (piece2 set): what was picked on each, and the kind.
        PrimitiveId piece2 = 0;
        PointRef ref1 = PointRef::Whole, ref2 = PointRef::Whole;
        ConstraintType kind = ConstraintType::Distance;
        std::uint8_t axis = 0;
        bool angle() const { return kind == ConstraintType::Angle; }
    };
    enum class DimensionResult { Ok, Conflict, Invalid };
    // Two pieces: with a piece (or one of its points, tapped) selected,
    // startPairDimension() makes the next tap pick the second piece or point;
    // then a request comes as for one piece.
    bool canStartPairDimension() const;
    void startPairDimension();
    bool pickingSecond() const { return pairFirstId_ != 0; }
    void cancelPairDimension();
    DimensionResult setPairDimension(const DimensionRequest& r, double value);
    // ---- Constraints on purpose ----
    // With a piece (or one of its points, tapped) selected, startConstrain()
    // makes the next tap pick the second piece or point (the same line again
    // for horizontal / vertical). Then a request comes with what can hold
    // between them; applyConstrain() adds the one chosen (solved, refused if
    // it can't be met; one undo step). Symmetric then wants the line to
    // mirror about: the next tap picks it.
    struct ConstrainChoice {
        std::string label;
        ConstraintType type = ConstraintType::Coincident;
        int variant = 0;  // Tangent between arcs/circles: 1 = one inside the other
    };
    struct ConstrainRequest {
        PrimitiveId a = 0, b = 0;
        PointRef ra = PointRef::Whole, rb = PointRef::Whole;
        std::vector<ConstrainChoice> choices;  // empty: nothing fits what was picked
    };
    enum class PickFor { Dimension, Constrain, Axis, Mirror };
    PickFor pickingFor() const { return pickFor_; }
    bool canStartConstrain() const;
    void startConstrain();
    std::optional<ConstrainRequest> takeConstrainRequest();
    std::vector<ConstrainChoice> constrainChoices(PrimitiveId a, PointRef ra, PrimitiveId b, PointRef rb) const;
    DimensionResult applyConstrain(const ConstrainRequest& r, std::size_t choice);
    // What happened when the mirror line was picked (Invalid: not a line).
    std::optional<DimensionResult> takeSymmetricResult();
    // Symmetry of two points or two like pieces (lines end to end, arcs and
    // circles by centre plus equal radius) about a line.
    std::vector<Constraint> symmetricConstraints(PrimitiveId a, PointRef ra, PrimitiveId b, PointRef rb,
                                                 PrimitiveId axis) const;
    // Mirror: with pieces selected (tapped or lassoed), startMirror() makes the
    // next tap pick the line to mirror across; the copies are added (tied to
    // the originals by symmetric constraints), one undo step, and selected.
    bool canStartMirror() const;
    void startMirror();
    // How the mirror went: the number of pieces copied, or 0 if the line
    // picked wasn't a line (or nothing could be copied).
    std::optional<int> takeMirrorResult();
    int mirrorSelectedAcross(PrimitiveId axis);  // the same without the tap
    // Adds constraints and solves; refused (nothing changes) if they can't all hold.
    DimensionResult applyConstraints(std::vector<Constraint> add, const char* name);
    bool cycleDimensionAxis(ConstraintId id);  // between two points: straight, horizontal, vertical
    bool flipDimensionAngle(ConstraintId id);  // an angle: the other one (180 minus)
    bool canDimensionSelected() const;
    void requestDimension();  // for the selected piece, or the selected dimension
    std::optional<DimensionRequest> takeDimensionRequest();
    DimensionResult setDimension(PrimitiveId piece, double value);
    ConstraintId selectedDimension() const { return selectedDimension_; }
    // Construction geometry: the selected piece(s) become construction pieces,
    // or back. One undo step. False if nothing is selected.
    bool toggleConstructionSelected();
    // True if the selected piece (or every lassoed piece) is construction.
    bool selectedIsConstruction() const;
    bool deleteDimension(ConstraintId id);
    bool toggleDimensionDriven(ConstraintId id);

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

    // ---- 3D clean up ----
    // Reads the selected strokes (or every stroke not yet read) as 3D
    // objects; each one found becomes a 3D suggestion, shown on the page,
    // switched with a tap on its label (on, cabinet depth for an oblique
    // drawing, off), added by acceptSuggestions (solids, and the strokes
    // marked as read; one undo step). Returns how many were found.
    struct Suggestion3D {
        Body3D body;
        std::optional<Body3D> cabinet;  // the half-depth reading (oblique only)
        int state = 0;                  // 0 on, 1 on with cabinet depth, 2 off
        const Body3D& shown() const { return state == 1 && cabinet ? *cabinet : body; }
    };
    int cleanUp3D();
    const std::vector<Suggestion3D>& suggestions3d() const { return suggestions3d_; }
    // For the app to place them in the scene (rest them on what is under them).
    std::vector<Suggestion3D>& suggestions3dToEdit() { return suggestions3d_; }
    bool toggleSuggestion3DAt(Vec2 p);
    int accept3D();  // done by acceptSuggestions; returns solids added
    // True once after 3D suggestions were accepted (the app shows the 3D view).
    bool takeAccepted3D() {
        const bool r = accepted3d_;
        accepted3d_ = false;
        return r;
    }
    Interpret3DOptions interpret3d;  // the app sets .view for free ink drawn in a 3D view
    std::string note3d;              // how the last 3D clean up read the drawing (empty: the usual way)
    // Suggests constraints for what changed: the selected piece(s), else the
    // pieces the last drag moved, else everything. Returns how many.
    int suggestNow();
    int suggestFor(const std::vector<PrimitiveId>& focus);
    // After a drag, suggest constraints for the pieces it moved.
    bool suggestAfterEdits = true;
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
        settleBarrel();
        const unsigned c = changes_;
        changes_ = kChangeNone;
        return c;
    }

private:
    enum class Mode { Idle, Drawing, Erasing, Lassoing, Dragging, DraggingText, DraggingDimension };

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
    // The pen's barrel button: a stroke begun with it held is a Select-tool
    // stroke whatever the tool. barrelReturn_ is the tool to go back to.
    std::optional<Tool> barrelReturn_;
    bool barrelHeld_ = false;  // hovering (or touching) with the barrel button held
    void barrelBegin(const PenEvent& e);
    void settleBarrel();
    bool somethingSelected() const;
    bool onSomething(Vec2 p) const;
    std::vector<StrokeId> selection_;
    std::vector<Vec2> lasso_;
    std::vector<Suggestion> suggestions_;
    SolveResult lastSolve_;
    std::optional<Continuation> lastJoin_;
    PrimitiveId selectedPrimitive_ = 0;
    // Text
    std::vector<Stroke> writing_;
    std::vector<StrokeId> writingFrom_;  // sketch strokes being turned into text (lasso "To text")
    double lastWriteMs_ = 0;
    bool recognized_ = false;
    std::vector<std::string> candidates_;
    std::optional<TextEditRequest> editRequest_;
    TextId selectedText_ = 0;
    std::vector<TextId> lassoTexts_;  // texts picked with the lasso
    ConstraintId selectedDimension_ = 0;
    ConstraintId dragDimension_ = 0;
    std::vector<Constraint> dragDimensionBefore_;
    std::optional<DimensionRequest> dimensionRequest_;
    PrimitiveId pairFirstId_ = 0;            // picking the second piece for a dimension
    PointRef pairFirstRef_ = PointRef::Whole;
    PrimitiveId lastHandleId_ = 0;           // the last handle tapped (a point to dimension from)
    PointRef lastHandleRef_ = PointRef::Whole;
    void pickSecond(PrimitiveId id, PointRef ref);
    void pickConstrainSecond(PrimitiveId firstId, PointRef firstRef, PrimitiveId id, PointRef ref);
    void pickAxis(PrimitiveId id);
    PickFor pickFor_ = PickFor::Dimension;
    std::vector<PrimitiveId> mirrorIds_;
    std::optional<int> mirrorResult_;
    std::vector<PrimitiveId> lastChanged_;  // the pieces the last drag moved
    std::vector<Suggestion3D> suggestions3d_;
    std::vector<Primitive> pendingSplines_;
    bool accepted3d_ = false;
    std::optional<ConstrainRequest> constrainRequest_;
    std::optional<DimensionResult> symmetricResult_;
    PrimitiveId symA_ = 0, symB_ = 0;
    PointRef symRa_ = PointRef::Whole, symRb_ = PointRef::Whole;
    DimensionResult applyDimension(Constraint proto, double value);
    TextId dragText_ = 0;
    Vec2 dragTextGrab_;
    std::vector<TextItem> dragTextBefore_;
    double lastEventMs_ = 0;
    std::optional<TextAttachment> attachFor(Vec2 anchor, const Rect& box) const;
    std::optional<TextId> hitTextAt(Vec2 p) const;
    bool renderedDimensionsAt(Vec2 p) const;  // a dimension's text is under p (and dimensions are shown)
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
