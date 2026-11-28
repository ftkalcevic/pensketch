// Turns a stream of PenEvents into document edits: drawing strokes, erasing,
// and palm rejection. This is the "application" side of pen input; the
// platform layer only feeds it events and draws what it reports.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "pensketch/constraints.h"
#include "pensketch/document.h"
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
    enum class Mode { Idle, Drawing, Erasing, Lassoing };

    void updateState(const PenEvent& e, bool contact);
    void begin(const PenEvent& e);
    void extend(const PenEvent& e);
    void finish();
    void abort();
    void eraseAlong(Vec2 a, Vec2 b);
    StrokePoint toPoint(const PenEvent& e) const;
    void finishLasso();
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
    // The preview and what it was worked out for.
    mutable Preview preview_;
    mutable std::uint64_t previewRevision_ = ~0ull;
    mutable std::vector<std::pair<Constraint, bool>> previewFor_;

    bool penInRange_ = false;
    PenState state_;
    unsigned changes_ = kChangeNone;
};

}  // namespace pensketch
