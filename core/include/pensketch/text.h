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
constexpr const char* kDefaultTextFont = "Segoe UI";
// The font size (em) is this fraction of a text's height: the line a font
// needs is about 1.28 em.
constexpr double kTextEmPerHeight = 0.78;

// How text looks: what the Text controls set, on selected text or for new text.
struct TextStyle {
    std::string font = kDefaultTextFont;
    double heightMm = kDefaultTextHeightMm;
    bool bold = false;
    bool italic = false;
};
// A change to some of it (unset parts are left alone); scale multiplies the height.
struct TextStyleChange {
    std::optional<std::string> font;
    std::optional<double> heightMm;
    std::optional<double> scale;
    std::optional<bool> bold;
    std::optional<bool> italic;
};

// The ISO lettering heights (mm) offered in the size list.
constexpr double kTextSizesMm[] = {1.8, 2.5, 3.5, 5.0, 7.0, 10.0, 14.0, 20.0};

// Font sizes in points, as font dialogs show them, and text heights in mm.
double textHeightFromPoints(double points);
double pointsFromTextHeight(double heightMm);

struct TextAttachment {
    PrimitiveId id = 0;
    PointRef ref = PointRef::Centre;  // which point of the piece (a line's centre is its middle)
    Vec2 offset;                      // from that point to the text's anchor, mm
};

struct TextItem {
    TextId id = 0;
    std::string text;                      // UTF-8, one line
    Vec2 anchor;                           // top-left of the text, mm (y down)
    double heightMm = kDefaultTextHeightMm;  // line height of the text, mm (written text: the ink's height)
    std::string font;                        // font family; empty means kDefaultTextFont
    bool bold = false;
    bool italic = false;
    std::optional<TextAttachment> attachedTo;  // a label that moves with a piece
    std::vector<Stroke> ink;               // the handwriting it was recognized from, if any

    bool operator==(const TextItem& o) const;
};

// Applies a style change to a text item. Returns true if anything changed.
bool applyStyle(TextItem& t, const TextStyleChange& c);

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
