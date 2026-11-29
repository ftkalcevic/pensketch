// Text on the sketch: labels now, dimension values later. A text item is
// typed, or written with the pen and recognized; written text keeps the ink
// it came from so it can go back to ink.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "pensketch/geometry.h"
#include "pensketch/primitive.h"
#include "pensketch/stroke.h"

namespace pensketch {

using TextId = std::uint64_t;

constexpr double kDefaultTextHeightMm = 3.5;  // the usual drawing text height

struct TextAttachment {
    PrimitiveId id = 0;
    PointRef ref = PointRef::Centre;  // which point of the piece (a line's centre is its middle)
    Vec2 offset;                      // from that point to the text's anchor, mm
};

struct TextItem {
    TextId id = 0;
    std::string text;                      // UTF-8, one line
    Vec2 anchor;                           // top-left of the text, mm (y down)
    double heightMm = kDefaultTextHeightMm;  // cap-to-descender height of the font
    std::optional<TextAttachment> attachedTo;  // a label that moves with a piece
    std::vector<Stroke> ink;               // the handwriting it was recognized from, if any

    bool operator==(const TextItem& o) const;
};

// The text's box in mm. The width is an estimate from the character count
// (the platform measures the real font when drawing); good enough to pick
// and place it.
Rect textBounds(const TextItem& t);
double estimateTextWidthMm(const std::string& text, double heightMm);

// The text item nearest p whose box (grown by `slop`) contains it.
std::optional<TextId> hitText(const std::vector<TextItem>& texts, Vec2 p, double slop);

// Where a text is now: an attached label sits at its piece's point plus its offset.
Vec2 textAnchorIn(const TextItem& t, const std::vector<Primitive>& geometry);

// Labels attached to pieces follow them: puts each attached text at its
// piece's point plus its offset. Drops attachments to pieces that are gone.
void followAttachments(std::vector<TextItem>& texts, const std::vector<Primitive>& geometry);

// ---- Recognizing handwriting ----

// What to expect: anything, or a number (a dimension value), which makes a
// recognizer much more reliable on short values.
enum class TextHint : std::uint8_t { Any, Number };

// A platform's handwriting recognizer. Strokes in (document mm), ranked
// guesses out (best first; empty if it couldn't read anything).
class TextRecognizer {
public:
    virtual ~TextRecognizer() = default;
    virtual std::vector<std::string> recognize(const std::vector<Stroke>& strokes, TextHint hint) = 0;
};

// The bounding box of some handwriting.
Rect inkBounds(const std::vector<Stroke>& strokes);

}  // namespace pensketch
