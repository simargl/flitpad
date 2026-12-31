// EditHelpers.h - pure text-editing logic (no FLTK), so it can be unit tested.
#ifndef EDIT_HELPERS_H
#define EDIT_HELPERS_H

#include <string>

namespace EditHelpers {

struct NewlineEdit {
    int delete_before;       // characters to delete before the cursor first
    std::string text;        // text to insert afterwards
    int cursor_back;         // then move the cursor this many characters back
    NewlineEdit() : delete_before(0), cursor_back(0) {}
};

// What pressing Enter should do. `before` / `after` are the parts of the
// current line left and right of the cursor.
//  * keeps the current indentation
//  * indents one level after { ( [ (and ':' in Python/Nim/YAML)
//  * splits "{|}" into an indented block
//  * Markdown: continues "- ", "1. ", "- [ ] " and "> "; Enter on an empty
//    item removes the marker and ends the list
NewlineEdit smart_newline(const std::string& language, const std::string& before,
                          const std::string& after, int indent_width);

// Prefix every non-empty line / remove up to `width` leading blanks.
std::string indent_lines(const std::string& block, int width);
std::string outdent_lines(const std::string& block, int width);

// Comment or uncomment a block of whole lines using the language's line-comment
// token. Returns false if the language has none. `all_commented` tells which
// way it went.
bool toggle_line_comments(const std::string& language, const std::string& block,
                          std::string& out, bool* all_commented = 0);

// A single replacement of doc[start, end) by `text`, plus where the caret and
// the selection (sel_start < 0: none) end up afterwards. valid == false: nothing to do.
struct RegionEdit {
    bool valid;
    int start, end;
    std::string text;
    int cursor;
    int sel_start, sel_end;
    RegionEdit() : valid(false), start(0), end(0), cursor(0), sel_start(-1), sel_end(-1) {}
};

// Whole-line commands on `doc`, acting on the lines touched by the selection
// [sel_start, sel_end) or, without a selection, on the caret's line.
// A selection that ends right after a newline does not include the next line.
RegionEdit duplicate_lines(const std::string& doc, int sel_start, int sel_end, int cursor, bool has_selection);
RegionEdit delete_lines(const std::string& doc, int sel_start, int sel_end, int cursor, bool has_selection);
RegionEdit move_lines(const std::string& doc, int sel_start, int sel_end, int cursor, bool has_selection, bool up);

// ---- auto-closing brackets and quotes ----
enum PairAction { PAIR_NONE = 0, PAIR_INSERT, PAIR_OVERTYPE, PAIR_WRAP };
// What typing `typed` should do given the characters right before and after the caret
// (0 at the start / end of the document). PAIR_INSERT: type the pair and put the caret
// between; PAIR_OVERTYPE: step over the closer that is already there; PAIR_WRAP: surround
// the selection. The closer for an opener is closer_of().
PairAction auto_pair(const std::string& language, char prev, char next, char typed, bool has_selection);
char closer_of(char opener);
// Backspace right between an empty pair, e.g. "(|)": delete both.
bool is_empty_pair(char prev, char next);

// ---- document / selection transforms ----
// Replace the differing middle of two texts by one edit, so the caret and undo stay local.
RegionEdit diff_edit(const std::string& before, const std::string& after, int cursor);

std::string trim_trailing_whitespace(const std::string& text);
// Leading indentation only: tabs -> `width` spaces / runs of `width` spaces -> tab.
std::string indentation_to_spaces(const std::string& text, int width);
std::string indentation_to_tabs(const std::string& text, int width);
// Sort whole lines (case-insensitive tiebreak by bytes; stable), optionally dropping repeats.
std::string sort_lines(const std::string& block, bool descending);
std::string unique_lines(const std::string& block);   // keeps the first of each repeated line
enum CaseMode { CASE_UPPER, CASE_LOWER, CASE_TITLE };
std::string change_case(const std::string& text, CaseMode mode);

// Join the lines touched by the selection (or the caret's line with the next one):
// the line break and the next line's indentation become a single space.
RegionEdit join_selected_lines(const std::string& doc, int sel_start, int sel_end, int cursor, bool has_selection);
// New empty line below / above the caret's line, indented like it (and after { ( [ : as Enter would).
RegionEdit open_line(const std::string& language, const std::string& doc, int cursor, bool below, int indent_width);

// Start of the word the caret would delete with Ctrl+Backspace / Ctrl+Delete.
int word_left(const std::string& doc, int pos);
int word_right(const std::string& doc, int pos);

}  // namespace EditHelpers

#endif
