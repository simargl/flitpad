// Tests UndoStack (per-file multi-level undo/redo). Run: make test
#include "../UndoStack.h"

#include <iostream>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

// a tiny model of the buffer so undo/redo can be checked end to end
static std::string apply_undo(std::string text, const UndoStack::Edit& e) { return text.replace(static_cast<size_t>(e.pos), e.added.size(), e.removed); }
static std::string apply_redo(std::string text, const UndoStack::Edit& e) { return text.replace(static_cast<size_t>(e.pos), e.removed.size(), e.added); }

int main() {
    UndoStack u;
    UndoStack::Edit e;
    CHECK(!u.can_undo() && !u.can_redo() && !u.undo(e) && !u.redo(e));

    // typing a word is one step
    std::string text = "";
    const char* word = "hello";
    for (int i = 0; i < 5; ++i) { u.record(i, "", std::string(1, word[i]), 0.1 * i); text += word[i]; }
    CHECK(u.steps() == 1);
    // Enter (with its auto-indent) ends the line's step; what is typed next is a new one, and so is a pause
    u.record(5, "", "\n  ", 0.6); text += "\n  ";
    CHECK(u.steps() == 1);
    u.record(8, "", "x", 0.7); text += "x";
    u.record(9, "", "z", 0.8); text += "z";
    CHECK(u.steps() == 2);
    u.record(10, "", "y", 5.0); text += "y";           // after a pause
    CHECK(u.steps() == 3);
    u.record(11, "", "a\nb", 5.1); text += "a\nb";     // a paste with a newline in it is its own step
    CHECK(u.steps() == 4);

    CHECK(u.undo(e)); text = apply_undo(text, e); CHECK(text == "hello\n  xzy");
    CHECK(u.undo(e)); text = apply_undo(text, e); CHECK(text == "hello\n  xz");
    CHECK(u.undo(e)); text = apply_undo(text, e); CHECK(text == "hello\n  ");
    CHECK(u.undo(e)); text = apply_undo(text, e); CHECK(text == "");
    CHECK(!u.can_undo() && u.can_redo());
    CHECK(u.redo(e)); text = apply_redo(text, e); CHECK(text == "hello\n  ");
    CHECK(u.redo(e)); text = apply_redo(text, e); CHECK(text == "hello\n  xz");
    CHECK(u.redo(e)); text = apply_redo(text, e); CHECK(text == "hello\n  xzy");
    CHECK(u.undo(e)); text = apply_undo(text, e); CHECK(text == "hello\n  xz");   // redo then undo again
    u.record(10, "", "!", 20.0); text += "!";         // a new edit drops redo
    CHECK(!u.can_redo());

    // backspace and forward delete merge
    UndoStack d;
    std::string t2 = "abcdef";
    d.record(5, "f", "", 0.0); t2 = "abcde";
    d.record(4, "e", "", 0.1); t2 = "abcd";
    d.record(3, "d", "", 0.2); t2 = "abc";
    CHECK(d.steps() == 1);
    CHECK(d.undo(e) && e.pos == 3 && e.removed == "def"); t2 = apply_undo(t2, e); CHECK(t2 == "abcdef");
    UndoStack f;
    f.record(1, "b", "", 0.0); f.record(1, "c", "", 0.1);     // "abcd" -> "ad" with Delete Delete
    CHECK(f.steps() == 1);
    CHECK(f.undo(e) && e.pos == 1 && e.removed == "bc");

    // typing over a selection, and pasting, are their own steps
    UndoStack s;
    s.record(0, "old", "new", 0.0);
    s.record(3, "", "x", 0.1);
    CHECK(s.steps() == 2);

    // a jump elsewhere does not merge
    UndoStack j;
    j.record(0, "", "a", 0.0); j.record(10, "", "b", 0.1);
    CHECK(j.steps() == 2);

    // break_group, and nothing to record
    UndoStack g;
    g.record(0, "", "a", 0.0); g.break_group(); g.record(1, "", "b", 0.1);
    CHECK(g.steps() == 2);
    g.record(2, "", "", 0.2);
    CHECK(g.steps() == 2);
    // after an undo, the next edit is not merged into the step that was undone
    UndoStack h;
    h.record(0, "", "a", 0.0);
    CHECK(h.undo(e) && h.redo(e));
    h.record(1, "", "b", 0.1);
    CHECK(h.steps() == 2);

    // limits drop the oldest steps
    UndoStack small(5);
    for (int i = 0; i < 20; ++i) small.record(i * 10, "", "z", i * 10.0);
    CHECK(small.steps() == 5);
    UndoStack tiny(1000, 600);
    for (int i = 0; i < 20; ++i) tiny.record(0, "", std::string(100, 'q'), i * 10.0);
    CHECK(tiny.steps() < 20 && tiny.steps() >= 1);

    // clear
    s.clear();
    CHECK(!s.can_undo() && !s.can_redo());

    if (failures) { std::cerr << failures << " of " << checks << " checks FAILED\n"; return 1; }
    std::cout << checks << "/" << checks << " undo checks passed\n";
    return 0;
}
