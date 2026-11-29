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
    std::vector<Primitive> savedGeometry_;
    std::vector<Constraint> savedConstraints_;
    std::vector<TextItem> savedTexts_;
};

// Replaces the text items (add, edit, move, delete text).
class TextCommand final : public Command {
public:
    TextCommand(std::string name, std::vector<TextItem> before, std::vector<TextItem> after)
        : name_(std::move(name)), before_(std::move(before)), after_(std::move(after)) {}
    void apply(Document& doc) override { doc.setTexts(after_); }
    void revert(Document& doc) override { doc.setTexts(before_); }
    std::string name() const override { return name_; }

private:
    std::string name_;
    std::vector<TextItem> before_, after_;
};

// Replaces the geometry and constraints (clean up, accepting constraints).
// Stores both versions; the ink is untouched.
class GeometryCommand final : public Command {
public:
    GeometryCommand(std::string name, std::vector<Primitive> beforeG, std::vector<Constraint> beforeC,
                    std::vector<Primitive> afterG, std::vector<Constraint> afterC)
        : name_(std::move(name)), beforeG_(std::move(beforeG)), beforeC_(std::move(beforeC)),
          afterG_(std::move(afterG)), afterC_(std::move(afterC)) {}
    void apply(Document& doc) override { doc.setGeometry(afterG_, afterC_); }
    void revert(Document& doc) override { doc.setGeometry(beforeG_, beforeC_); }
    std::string name() const override { return name_; }

private:
    std::string name_;
    std::vector<Primitive> beforeG_;
    std::vector<Constraint> beforeC_;
    std::vector<Primitive> afterG_;
    std::vector<Constraint> afterC_;
};

// Replaces the 3D solids.
class SolidsCommand final : public Command {
public:
    SolidsCommand(std::string name, std::vector<Solid> before, std::vector<Solid> after)
        : name_(std::move(name)), before_(std::move(before)), after_(std::move(after)) {}
    void apply(Document& doc) override { doc.setSolids(after_); }
    void revert(Document& doc) override { doc.setSolids(before_); }
    std::string name() const override { return name_; }

private:
    std::string name_;
    std::vector<Solid> before_;
    std::vector<Solid> after_;
};

// Marks strokes as read into solids (3D clean up), or back.
class MarkStrokesCommand final : public Command {
public:
    explicit MarkStrokesCommand(std::vector<std::pair<StrokeId, SolidId>> marks) : marks_(std::move(marks)) {}
    void apply(Document& doc) override {
        before_.clear();
        for (const auto& [id, solid] : marks_) {
            const Stroke* s = doc.find(id);
            before_.push_back({id, s ? s->solid : 0});
            doc.setStrokeSolid(id, solid);
        }
    }
    void revert(Document& doc) override {
        for (const auto& [id, solid] : before_) doc.setStrokeSolid(id, solid);
    }
    std::string name() const override { return "Mark strokes"; }

private:
    std::vector<std::pair<StrokeId, SolidId>> marks_, before_;
};

// Several commands as one undo step (a stroke and the geometry it joined).
class CompositeCommand final : public Command {
public:
    CompositeCommand(std::string name, std::vector<std::unique_ptr<Command>> parts)
        : name_(std::move(name)), parts_(std::move(parts)) {}
    void apply(Document& doc) override {
        for (auto& p : parts_) p->apply(doc);
    }
    void revert(Document& doc) override {
        for (auto it = parts_.rbegin(); it != parts_.rend(); ++it) (*it)->revert(doc);
    }
    std::string name() const override { return name_; }

private:
    std::string name_;
    std::vector<std::unique_ptr<Command>> parts_;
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
