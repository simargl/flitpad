// Fuzzy.h - fuzzy matching for the command palette / quick open, and the
// approximate "go to symbol" scanner. No FLTK: it is covered by tests/test_fuzzy.cxx.
#ifndef FUZZY_H
#define FUZZY_H

#include <string>
#include <vector>

namespace Fuzzy {

// Case-insensitive subsequence match of `query` in `text`.
// Returns -1 when `query` does not match, otherwise a score >= 0 (higher is better):
// consecutive characters, characters after a separator or at a camelCase hump, and
// matches inside the file name (after the last '/') score more.
// `positions`, when given, receives the byte index in `text` of every matched character.
int score(const std::string& query, const std::string& text, std::vector<int>* positions = nullptr);

struct Symbol {
    int line;            // 0-based line number
    std::string name;
    std::string kind;    // "fn", "class", "type", "method", "#", ...
};

// Functions, classes, headings ... found line by line with simple, language-specific
// rules (no parsing), so it is approximate. At most `max_symbols` are returned.
std::vector<Symbol> find_symbols(const std::string& language, const std::string& text, size_t max_symbols = 5000);

// The symbol that contains `line0` (0-based): the last one that starts at or above it (symbols are in
// line order); -1 when the line is above the first one.
int symbol_at_line(const std::vector<Symbol>& symbols, int line0);

}  // namespace Fuzzy

#endif
