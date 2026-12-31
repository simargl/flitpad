// UndoStack.h - per-file multi-level undo and redo. FLTK's own text-buffer undo keeps a single step for
// one buffer at a time (an undo is lost when you edit another file, and undoes everything typed so far),
// so each tab keeps its own list of edits instead. No FLTK; covered by tests/test_undo.cxx.
//
// An edit is "at byte `pos`, the text `removed` was replaced by `added`". Typing, backspacing and
// forward-deleting in a row are merged into one step (a new step after a pause, a newline, or a jump).
#ifndef UNDO_STACK_H
#define UNDO_STACK_H

#include <cstddef>
#include <string>
#include <vector>

class UndoStack {
public:
    struct Edit {
        int pos;
        std::string removed, added;
        double time;   // when the last piece of this step happened (seconds, any clock)
        Edit() : pos(0), time(0) {}
    };

    explicit UndoStack(size_t max_steps = 2000, size_t max_bytes = 32u * 1024 * 1024)
        : max_steps_(max_steps), max_bytes_(max_bytes), bytes_(0) {}

    // Something changed in the buffer. Clears redo. `now` is seconds on any steady clock.
    void record(int pos, const std::string& removed, const std::string& added, double now);

    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }
    // To undo: replace [e.pos, e.pos + e.added.size()) by e.removed.  To redo: replace
    // [e.pos, e.pos + e.removed.size()) by e.added.  Each moves the step to the other list.
    bool undo(Edit& e);
    bool redo(Edit& e);

    void clear() { undo_.clear(); redo_.clear(); bytes_ = 0; }
    void break_group() { no_merge_ = true; }     // the next edit starts a new step
    size_t steps() const { return undo_.size(); }

    static const double MERGE_WINDOW;            // seconds between pieces of one step

private:
    std::vector<Edit> undo_, redo_;
    size_t max_steps_, max_bytes_, bytes_;
    bool no_merge_ = false;

    static size_t size_of(const Edit& e) { return e.removed.size() + e.added.size() + 48; }
    bool merge(const Edit& n);
    void trim();
};

#endif
