// Text: items, the file format, the Text tool (writing, recognizing after a
// pause, picking a guess), typed text, labels attached to pieces, editing.
#include "pensketch/ink_controller.h"
#include "pensketch/ribbon.h"
#include "pensketch/sketch_io.h"
#include "pensketch/text.h"
#include "sketch_helpers.h"
#include "testing.h"

using namespace pensketch;
using testhelp::PathBuilder;

namespace {

// Says the same thing whatever it is shown, and counts how often it was asked.
struct FakeRecognizer : TextRecognizer {
    std::vector<std::string> answer{"M6", "MG", "m6"};
    int calls = 0;
    TextHint lastHint = TextHint::Any;
    std::size_t lastStrokes = 0;
    std::vector<std::string> recognize(const std::vector<Stroke>& strokes, TextHint hint) override {
        ++calls;
        lastHint = hint;
        lastStrokes = strokes.size();
        return answer;
    }
};

PenEvent ev(PenAction a, Vec2 p, double t) {
    PenEvent e;
    e.action = a;
    e.kind = PointerKind::Pen;
    e.pointerId = 1;
    e.pos = p;
    e.timeMs = t;
    e.pressure = 0.6;
    e.hasPressure = true;
    return e;
}

// A stroke written over 40 ms starting at time t.
void write(InkController& ink, Vec2 from, Vec2 to, double t) {
    ink.handle(ev(PenAction::Down, from, t));
    for (int i = 1; i <= 8; ++i) ink.handle(ev(PenAction::Move, lerp(from, to, i / 8.0), t + 5.0 * i));
    ink.handle(ev(PenAction::Up, to, t + 40));
}

void tap(InkController& ink, Vec2 p, double t) {
    ink.handle(ev(PenAction::Down, p, t));
    ink.handle(ev(PenAction::Up, p, t + 10));
}

}  // namespace

TEST(Text, BoundsAndHits) {
    TextItem t;
    t.id = 1;
    t.text = "Bearing";
    t.anchor = {10, 20};
    t.heightMm = 4;
    const Rect b = textBounds(t);
    CHECK_NEAR(b.minX, 10.0, 1e-12);
    CHECK_NEAR(b.height(), 4.0, 1e-12);
    CHECK(b.width() > 10.0 && b.width() < 25.0);  // about 0.55 x height per character
    CHECK_NEAR(estimateTextWidthMm("\xC3\x98" "10", 4), 3 * 0.55 * 4, 1e-12);  // "Ø10": characters, not bytes
    const std::vector<TextItem> all{t};
    CHECK(hitText(all, {12, 22}, 0.5).has_value());
    CHECK(!hitText(all, {12, 40}, 0.5).has_value());
}

TEST(Text, SavesAndLoadsWithInkAndAttachment) {
    Document doc;
    Primitive l = Primitive::line({0, 0}, {40, 0});
    l.id = 3;
    doc.setGeometry({l}, {});
    TextItem t;
    t.text = "\xC3\x98" "10 shaft";  // UTF-8 survives
    t.anchor = {20, -6};
    t.heightMm = 3.5;
    t.attachedTo = TextAttachment{3, PointRef::Centre, {0, -6}};
    t.ink.push_back(PathBuilder({20, -6}).lineTo({24, -3}).stroke());
    TextItem plain;
    plain.text = "NOTE";
    plain.anchor = {0, 50};
    doc.setTexts({t, plain});
    const Document back = loadFromString(saveToString(doc));
    CHECK_EQ(back.texts().size(), static_cast<std::size_t>(2));
    CHECK(back.texts()[0] == doc.texts()[0]);
    CHECK(back.texts()[0].attachedTo.has_value());
    CHECK_EQ(back.texts()[0].ink.size(), static_cast<std::size_t>(1));
    CHECK_EQ(back.texts()[1].text, std::string("NOTE"));
    // Older files have no texts and still load.
    const Document old = loadFromString(R"({"format":"pensketch","version":3,"strokes":[]})");
    CHECK(old.texts().empty());
}

TEST(TextTool, WritingIsRecognizedAfterAPauseAndPicked) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    FakeRecognizer rec;
    ink.recognizer = &rec;
    ink.setTool(Tool::Text);
    // Write an "M" and a "6": held as writing, not added to the sketch.
    write(ink, {10, 10}, {12, 4}, 0);
    write(ink, {12, 4}, {14, 10}, 100);
    write(ink, {17, 4}, {17, 10}, 200);
    CHECK(doc.empty());
    CHECK_EQ(ink.writing().size(), static_cast<std::size_t>(3));
    CHECK(!ink.tick(500));  // still writing (less than the pause)
    CHECK_EQ(rec.calls, 0);
    CHECK(ink.tick(240 + 1000));  // a 1 s pause: recognized
    CHECK_EQ(rec.calls, 1);
    CHECK_EQ(rec.lastStrokes, static_cast<std::size_t>(3));
    CHECK(ink.writingRecognized());
    CHECK_EQ(ink.candidates().size(), static_cast<std::size_t>(3));
    CHECK(ink.writingPending());  // the handwriting stays until a guess is picked
    // Pick the second guess.
    CHECK(ink.acceptWriting(1));
    CHECK(!ink.writingPending());
    CHECK_EQ(doc.texts().size(), static_cast<std::size_t>(1));
    const TextItem& t = doc.texts()[0];
    CHECK_EQ(t.text, std::string("MG"));
    CHECK_NEAR(t.anchor.x, 10.0, 0.01);  // where it was written
    CHECK(t.heightMm > 4.0 && t.heightMm < 6.0);  // about the size it was written (6 mm tall)
    CHECK_EQ(t.ink.size(), static_cast<std::size_t>(3));
    // Undo takes the text away; back to ink brings the handwriting into the sketch.
    CHECK(ink.undo());
    CHECK(doc.texts().empty());
    CHECK(ink.redo());
    CHECK(ink.textToInk(doc.texts()[0].id));
    CHECK(doc.texts().empty());
    CHECK_EQ(doc.size(), static_cast<std::size_t>(3));
}

TEST(TextTool, MoreWritingAfterAGuessGuessesAgain) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    FakeRecognizer rec;
    ink.recognizer = &rec;
    ink.setTool(Tool::Text);
    write(ink, {10, 10}, {10, 4}, 0);
    ink.recognizeWriting();  // "Done"
    CHECK(ink.writingRecognized());
    write(ink, {13, 10}, {13, 4}, 2000);  // carried on writing
    CHECK(!ink.writingRecognized());
    CHECK(ink.candidates().empty());
    CHECK(ink.tick(2040 + 1000));
    CHECK_EQ(rec.lastStrokes, static_cast<std::size_t>(2));
}

TEST(TextTool, KeepAsInkCancelAndLeavingTheTool) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    FakeRecognizer rec;
    ink.recognizer = &rec;
    ink.setTool(Tool::Text);
    write(ink, {10, 10}, {10, 4}, 0);
    ink.writingToInk();
    CHECK_EQ(doc.size(), static_cast<std::size_t>(1));  // it was sketch ink after all
    CHECK(ink.undo());
    CHECK(doc.empty());
    write(ink, {10, 10}, {10, 4}, 100);
    ink.cancelWriting();
    CHECK(doc.empty());
    CHECK(!ink.writingPending());
    // Leaving the tool with unread writing keeps it as ink.
    write(ink, {10, 10}, {10, 4}, 200);
    ink.setTool(Tool::Draw);
    CHECK_EQ(doc.size(), static_cast<std::size_t>(1));
}

TEST(TextTool, TapAsksForATextBoxAndTypedTextBecomesALabel) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    Primitive l = Primitive::line({0, 0}, {40, 0});
    l.id = 7;
    doc.setGeometry({l}, {});
    ink.setTool(Tool::Text);
    tap(ink, {18, -5}, 0);
    auto req = ink.takeTextEditRequest();
    CHECK(req.has_value() && req->edit == 0);
    CHECK_NEAR(req->at.x, 18.0, 1e-9);
    CHECK(!ink.takeTextEditRequest().has_value());  // taken once
    // Typed near the line's middle: it becomes the line's label.
    const TextId id = ink.addText(req->at, "Shaft");
    CHECK(id != 0);
    const TextItem* t = doc.findText(id);
    CHECK(t && t->attachedTo.has_value() && t->attachedTo->id == 7);
    CHECK_NEAR(t->heightMm, kDefaultTextHeightMm, 1e-12);
    // The label follows the line when it moves.
    Primitive moved = l;
    moved.a = moved.a + Vec2{0, 30};
    moved.b = moved.b + Vec2{0, 30};
    doc.setGeometry({moved}, {});
    CHECK_NEAR(ink.textAnchor(*doc.findText(id)).y, 25.0, 1e-9);
    // A tap on the text asks to edit it; editing and deleting are undoable.
    tap(ink, ink.textAnchor(*doc.findText(id)) + Vec2{1, 1}, 100);
    req = ink.takeTextEditRequest();
    CHECK(req && req->edit == id);
    CHECK(ink.setTextString(id, "Output shaft"));
    CHECK_EQ(doc.findText(id)->text, std::string("Output shaft"));
    CHECK(ink.setTextString(id, ""));  // emptied: deleted
    CHECK(doc.texts().empty());
    CHECK(ink.undo());
    CHECK_EQ(doc.findText(id)->text, std::string("Output shaft"));
    // Far from any piece: a plain text.
    const TextId far = ink.addText({200, 200}, "Note");
    CHECK(!doc.findText(far)->attachedTo.has_value());
}

TEST(TextTool, SelectMovesAndDeletesText) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    ink.setTool(Tool::Text);
    const TextId id = ink.addText({50, 50}, "Label");
    ink.setTool(Tool::Select);
    // Drag it by its middle.
    ink.handle(ev(PenAction::Down, {53, 51.5}, 0));
    ink.handle(ev(PenAction::Move, {63, 61.5}, 10));
    ink.handle(ev(PenAction::Up, {63, 61.5}, 20));
    CHECK_NEAR(doc.findText(id)->anchor.x, 60.0, 1e-9);
    CHECK_EQ(ink.selectedText(), id);
    CHECK(ink.undo());
    CHECK_NEAR(doc.findText(id)->anchor.x, 50.0, 1e-9);
    // Tap selects it; delete removes it.
    tap(ink, {53, 51.5}, 100);
    CHECK_EQ(ink.selectedText(), id);
    CHECK(ink.deleteText(id));
    CHECK(doc.texts().empty());
    CHECK_EQ(ink.selectedText(), static_cast<TextId>(0));
}

TEST(TextTool, LassoedInkBecomesText) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    FakeRecognizer rec;
    rec.answer = {"A1"};
    ink.recognizer = &rec;
    ink.autoJoin = false;
    // Written in the Draw tool by mistake.
    write(ink, {10, 10}, {12, 4}, 0);
    write(ink, {16, 4}, {16, 10}, 100);
    CHECK_EQ(doc.size(), static_cast<std::size_t>(2));
    ink.setTool(Tool::Select);
    ink.selectAll();
    CHECK(ink.lassoToText());
    CHECK(ink.writingRecognized());
    CHECK_EQ(ink.candidates()[0], std::string("A1"));
    CHECK(ink.acceptWriting(0));
    CHECK(doc.empty());  // the ink moved into the text
    CHECK_EQ(doc.texts().size(), static_cast<std::size_t>(1));
    CHECK(ink.undo());  // one step back: the ink is sketch ink again
    CHECK_EQ(doc.size(), static_cast<std::size_t>(2));
    CHECK(doc.texts().empty());
}

TEST(Text, ClearAllTakesTextAndUndoBringsItBack) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    ink.addText({0, 0}, "A");
    write(ink, {0, 10}, {10, 10}, 0);
    ink.clear();
    CHECK(doc.texts().empty());
    CHECK(ink.undo());
    CHECK_EQ(doc.texts().size(), static_cast<std::size_t>(1));
}

TEST(TextStyle, NewTextTakesTheStyleWrittenTextKeepsItsInkHeight) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    FakeRecognizer rec;
    ink.recognizer = &rec;
    // Nothing selected: the controls set the style for new text.
    TextStyleChange c;
    c.font = "Arial";
    c.heightMm = 5.0;
    c.bold = true;
    CHECK(!ink.applyTextStyle(c));  // no text changed
    CHECK_EQ(ink.currentTextStyle().font, std::string("Arial"));
    CHECK_NEAR(ink.currentTextStyle().heightMm, 5.0, 1e-12);
    const TextId typed = ink.addText({0, 0}, "Typed");
    CHECK_EQ(doc.findText(typed)->font, std::string("Arial"));
    CHECK_NEAR(doc.findText(typed)->heightMm, 5.0, 1e-12);
    CHECK(doc.findText(typed)->bold);
    // Written text: the font from the style, the height from the ink (6 mm tall writing).
    ink.setTool(Tool::Text);
    write(ink, {50, 10}, {52, 4}, 0);
    write(ink, {55, 4}, {55, 10}, 100);
    ink.recognizeWriting();
    CHECK(ink.acceptWriting(0));
    const TextItem& w = doc.texts().back();
    CHECK_EQ(w.font, std::string("Arial"));
    CHECK(w.bold);
    CHECK(w.heightMm > 4.0 && w.heightMm < 6.0);  // not the 5.0 set for typing: the ink's size
}

TEST(TextStyle, ChangesTheSelectedTextsInOneUndoStep) {
    Document doc;
    UndoStack undo;
    InkController ink(doc, undo);
    const TextId a = ink.addText({0, 0}, "One");
    const TextId b = ink.addText({0, 20}, "Two");
    const TextId other = ink.addText({100, 100}, "Elsewhere");
    ink.setTool(Tool::Select);
    // Lasso the first two.
    double t = 0;
    const std::vector<Vec2> lasso{{-5, -5}, {40, -5}, {40, 30}, {-5, 30}, {-5, -5}};
    ink.handle(ev(PenAction::Down, lasso[0], t += 5));
    for (std::size_t i = 1; i < lasso.size(); ++i) ink.handle(ev(PenAction::Move, lasso[i], t += 5));
    ink.handle(ev(PenAction::Up, lasso.back(), t += 5));
    CHECK_EQ(ink.selectedTexts().size(), static_cast<std::size_t>(2));
    TextStyleChange c;
    c.font = "Consolas";
    c.scale = 2.0;
    CHECK(ink.applyTextStyle(c));
    CHECK_EQ(doc.findText(a)->font, std::string("Consolas"));
    CHECK_NEAR(doc.findText(b)->heightMm, 2 * kDefaultTextHeightMm, 1e-12);
    CHECK(doc.findText(other)->font.empty() || doc.findText(other)->font == kDefaultTextFont);  // not selected
    CHECK_EQ(ink.currentTextStyle().font, std::string("Consolas"));  // the controls show the selection
    CHECK_EQ(ink.textStyle.font, std::string(kDefaultTextFont));     // new text unchanged
    CHECK(ink.undo());  // both back in one step
    CHECK(doc.findText(a)->font != "Consolas");
    CHECK_NEAR(doc.findText(b)->heightMm, kDefaultTextHeightMm, 1e-12);
    // One text tapped: italic toggles on it.
    ink.clearSelection();
    ink.handle(ev(PenAction::Down, {2, 1.5}, t += 5));
    ink.handle(ev(PenAction::Up, {2, 1.5}, t += 5));
    CHECK_EQ(ink.selectedText(), a);
    TextStyleChange it;
    it.italic = true;
    CHECK(ink.applyTextStyle(it));
    CHECK(doc.findText(a)->italic);
    CHECK(!doc.findText(b)->italic);
}

TEST(TextStyle, FontFieldsSaveAndOldFilesDefault) {
    Document doc;
    TextItem t;
    t.text = "Styled";
    t.anchor = {1, 2};
    t.font = "Arial";
    t.bold = true;
    t.italic = true;
    t.heightMm = 7;
    doc.setTexts({t});
    const Document back = loadFromString(saveToString(doc));
    CHECK(back.texts()[0] == doc.texts()[0]);
    const Document plain = loadFromString(
        R"({"format":"pensketch","version":4,"strokes":[],"texts":[{"text":"x","at":[0,0],"height":3.5}]})");
    CHECK(plain.texts()[0].font.empty());
    CHECK(!plain.texts()[0].bold && !plain.texts()[0].italic);
    CHECK_NEAR(textHeightFromPoints(pointsFromTextHeight(3.5)), 3.5, 1e-12);
}

TEST(Ribbon, LabelsCanChange) {
    Ribbon r({{"Text", {{1, "Font", "a"}, {2, "Size", "b"}}}});
    CHECK(r.setLabel(1, "Arial"));
    CHECK(!r.setLabel(1, "Arial"));  // already
    CHECK_EQ(r.groups()[0].buttons[0].label, std::string("Arial"));
    CHECK(!r.setLabel(99, "x"));
}
