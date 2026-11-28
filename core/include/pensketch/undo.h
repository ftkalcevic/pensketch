// Undo and redo for document edits, as a stack of reversible commands.
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "pensketch/document.h"

namespace pensketch {

class Command {
public:
    virtual ~Command() = default;
    virtual void apply(Document& doc) = 0;   // do / redo
    virtual void revert(Document& doc) = 0;  // undo
    virtual std::string name() const = 0;
};

// Adds one stroke.
class AddStrokeCommand final : public Command {
public:
    explicit AddStrokeCommand(Stroke stroke) : stroke_(std::move(stroke)) {}
    void apply(Document& doc) override;
    void revert(Document& doc) override;
    std::string name() const override { return "Draw"; }
    StrokeId strokeId() const { return stroke_.id; }

private:
    Stroke stroke_;
};

// Removes a set of strokes (an eraser pass). Remembers where each one was so
// undo restores the original drawing order.
class EraseStrokesCommand final : public Command {
public:
    // Built from strokes already removed from the document, in removal order.
    explicit EraseStrokesCommand(std::vector<Document::Removed> removed);
    void apply(Document& doc) override;
    void revert(Document& doc) override;
    std::string name() const override { return "Erase"; }
    std::size_t count() const { return removed_.size(); }

private:
    std::vector<Document::Removed> removed_;  // in removal order
};

// Removes every stroke.
class ClearCommand final : public Command {
public:
    void apply(Document& doc) override;
    void revert(Document& doc) override;
    std::string name() const override { return "Clear"; }

private:
    std::vector<Stroke> saved_;
};

class UndoStack {
public:
    explicit UndoStack(std::size_t limit = 500) : limit_(limit) {}

    // Applies the command to the document and records it. Clears redo.
    void execute(std::unique_ptr<Command> cmd, Document& doc);
    // Records a command whose effect is already in the document.
    void pushApplied(std::unique_ptr<Command> cmd);

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo(Document& doc);
    bool redo(Document& doc);
    void clear();

    std::size_t undoCount() const { return undo_.size(); }
    std::size_t redoCount() const { return redo_.size(); }
    std::string undoName() const { return canUndo() ? undo_.back()->name() : std::string(); }
    std::string redoName() const { return canRedo() ? redo_.back()->name() : std::string(); }

    // True when nothing changed since markClean() (used for "save changes?").
    bool isClean() const { return cleanIndex_ == static_cast<long long>(undo_.size()); }
    void markClean() { cleanIndex_ = static_cast<long long>(undo_.size()); }

private:
    void push(std::unique_ptr<Command> cmd);

    std::vector<std::unique_ptr<Command>> undo_;
    std::vector<std::unique_ptr<Command>> redo_;
    std::size_t limit_;
    long long cleanIndex_ = 0;  // -1 when the clean state can no longer be reached
};

}  // namespace pensketch
