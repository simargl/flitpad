#include "UndoStack.h"

#include <algorithm>

const double UndoStack::MERGE_WINDOW = 1.5;

bool UndoStack::merge(const Edit& n) {
    if (undo_.empty() || no_merge_) return false;
    Edit& last = undo_.back();
    if (n.time - last.time > MERGE_WINDOW || n.time < last.time) return false;
    const bool last_insert = last.removed.empty() && !last.added.empty();
    const bool new_insert = n.removed.empty() && !n.added.empty();
    if (last_insert && new_insert) {   // typing on
        if (n.pos != last.pos + static_cast<int>(last.added.size())) return false;
        // Enter (with its auto-indent) closes the step it ends; nothing is merged after a newline
        if (last.added.find('\n') != std::string::npos) return false;
        const size_t nl = n.added.find('\n');
        if (nl != std::string::npos && (nl != 0 || n.added.find_first_not_of(" \t", 1) != std::string::npos)) return false;
        if (last.added.size() >= 200) return false;
        last.added += n.added;
    } else if (last.added.empty() && n.added.empty() && !last.removed.empty() && !n.removed.empty()) {
        if (n.pos + static_cast<int>(n.removed.size()) == last.pos) {          // backspace
            last.removed = n.removed + last.removed;
            last.pos = n.pos;
        } else if (n.pos == last.pos) {                                         // forward delete
            last.removed += n.removed;
        } else {
            return false;
        }
        if (last.removed.size() > 4000) return false;
    } else {
        return false;
    }
    last.time = n.time;
    bytes_ += n.added.size() + n.removed.size();
    return true;
}

void UndoStack::trim() {
    size_t drop = 0;
    while ((undo_.size() - drop > max_steps_ || bytes_ > max_bytes_) && drop + 1 < undo_.size()) {
        bytes_ -= std::min(bytes_, size_of(undo_[drop]));
        ++drop;
    }
    if (drop) undo_.erase(undo_.begin(), undo_.begin() + static_cast<long>(drop));
}

void UndoStack::record(int pos, const std::string& removed, const std::string& added, double now) {
    if (removed.empty() && added.empty()) return;
    redo_.clear();
    Edit e;
    e.pos = pos; e.removed = removed; e.added = added; e.time = now;
    if (merge(e)) { no_merge_ = false; trim(); return; }
    no_merge_ = false;
    bytes_ += size_of(e);
    undo_.push_back(e);
    trim();
}

bool UndoStack::undo(Edit& e) {
    if (undo_.empty()) return false;
    e = undo_.back();
    undo_.pop_back();
    bytes_ -= std::min(bytes_, size_of(e));
    redo_.push_back(e);
    no_merge_ = true;
    return true;
}

bool UndoStack::redo(Edit& e) {
    if (redo_.empty()) return false;
    e = redo_.back();
    redo_.pop_back();
    undo_.push_back(e);
    bytes_ += size_of(e);
    no_merge_ = true;
    return true;
}
