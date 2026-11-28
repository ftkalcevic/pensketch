// Turns a stream of PenEvents into document edits: drawing strokes, erasing,
// and palm rejection. This is the "application" side of pen input; the
// platform layer only feeds it events and draws what it reports.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "pensketch/document.h"
#include "pensketch/pen_event.h"
#include "pensketch/pressure.h"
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
};

class InkController {
public:
    InkController(Document& doc, UndoStack& undo) : doc_(doc), undo_(undo) {}

    // Settings (safe to change between strokes).
    StrokeStyle style;
    PressureCurve curve;
    double eraserRadiusMm = 2.0;
    bool touchDraws = false;  // fingers draw only when this is on and no pen is near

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
    enum class Mode { Idle, Drawing, Erasing };

    void updateState(const PenEvent& e, bool contact);
    void begin(const PenEvent& e);
    void extend(const PenEvent& e);
    void finish();
    void abort();
    void eraseAlong(Vec2 a, Vec2 b);
    StrokePoint toPoint(const PenEvent& e) const;

    Document& doc_;
    UndoStack& undo_;

    Mode mode_ = Mode::Idle;
    std::uint32_t activePointer_ = 0;
    PointerKind activeKind_ = PointerKind::Pen;
    double strokeStartMs_ = 0.0;
    Stroke active_;
    Vec2 lastErasePos_;
    std::vector<Document::Removed> erased_;

    bool penInRange_ = false;
    PenState state_;
    unsigned changes_ = kChangeNone;
};

}  // namespace pensketch
