#include <memory>

#include "pensketch/undo.h"
#include "testing.h"

using namespace pensketch;

namespace {
Stroke dot(double x) {
    Stroke s;
    s.points = {{{x, 0}}};
    return s;
}
std::vector<StrokeId> ids(const Document& d) {
    std::vector<StrokeId> v;
    for (const auto& s : d.strokes()) v.push_back(s.id);
    return v;
}
}  // namespace

TEST(Undo, AddUndoRedo) {
    Document d;
    UndoStack u;
    u.execute(std::make_unique<AddStrokeCommand>(dot(1)), d);
    CHECK_EQ(d.size(), std::size_t(1));
    const auto id = d.strokes()[0].id;
    CHECK(u.canUndo());
    CHECK(!u.canRedo());
    CHECK_EQ(u.undoName(), std::string("Draw"));
    CHECK(u.undo(d));
    CHECK(d.empty());
    CHECK(u.canRedo());
    CHECK(u.redo(d));
    CHECK_EQ(d.size(), std::size_t(1));
    CHECK_EQ(d.strokes()[0].id, id);  // same id after redo
}

TEST(Undo, UndoOnEmptyStackDoesNothing) {
    Document d;
    UndoStack u;
    CHECK(!u.undo(d));
    CHECK(!u.redo(d));
}

TEST(Undo, NewCommandClearsRedo) {
    Document d;
    UndoStack u;
    u.execute(std::make_unique<AddStrokeCommand>(dot(1)), d);
    u.undo(d);
    u.execute(std::make_unique<AddStrokeCommand>(dot(2)), d);
    CHECK(!u.canRedo());
    CHECK_EQ(u.undoCount(), std::size_t(1));
}

TEST(Undo, EraseRestoresOriginalOrder) {
    Document d;
    for (int i = 0; i < 5; ++i) d.add(dot(i));
    const auto before = ids(d);
    // Erase strokes 1 and 3 (as the eraser would, one at a time).
    std::vector<Document::Removed> removed;
    removed.push_back(*d.remove(before[3]));
    removed.push_back(*d.remove(before[1]));
    UndoStack u;
    u.pushApplied(std::make_unique<EraseStrokesCommand>(std::move(removed)));
    CHECK_EQ(d.size(), std::size_t(3));
    u.undo(d);
    CHECK(ids(d) == before);
    u.redo(d);
    CHECK_EQ(d.size(), std::size_t(3));
    CHECK(d.find(before[1]) == nullptr);
    CHECK(d.find(before[3]) == nullptr);
    u.undo(d);
    CHECK(ids(d) == before);
}

TEST(Undo, ClearAndUndo) {
    Document d;
    for (int i = 0; i < 3; ++i) d.add(dot(i));
    const auto before = ids(d);
    UndoStack u;
    u.execute(std::make_unique<ClearCommand>(), d);
    CHECK(d.empty());
    CHECK_EQ(u.undoName(), std::string("Clear"));
    u.undo(d);
    CHECK(ids(d) == before);
    u.redo(d);
    CHECK(d.empty());
}

TEST(Undo, LimitDropsOldest) {
    Document d;
    UndoStack u(3);
    for (int i = 0; i < 5; ++i) u.execute(std::make_unique<AddStrokeCommand>(dot(i)), d);
    CHECK_EQ(u.undoCount(), std::size_t(3));
    while (u.undo(d)) {}
    CHECK_EQ(d.size(), std::size_t(2));  // the two oldest can't be undone
}

TEST(Undo, CleanTracking) {
    Document d;
    UndoStack u;
    CHECK(u.isClean());
    u.execute(std::make_unique<AddStrokeCommand>(dot(1)), d);
    CHECK(!u.isClean());
    u.markClean();
    CHECK(u.isClean());
    u.execute(std::make_unique<AddStrokeCommand>(dot(2)), d);
    CHECK(!u.isClean());
    u.undo(d);
    CHECK(u.isClean());
    u.undo(d);
    CHECK(!u.isClean());
    u.redo(d);
    CHECK(u.isClean());
}

TEST(Undo, CleanStateLostWhenBranchingAway) {
    Document d;
    UndoStack u;
    u.execute(std::make_unique<AddStrokeCommand>(dot(1)), d);
    u.markClean();
    u.undo(d);
    u.execute(std::make_unique<AddStrokeCommand>(dot(2)), d);  // the saved state is gone
    CHECK(!u.isClean());
    u.undo(d);
    CHECK(!u.isClean());
}
