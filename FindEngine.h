// FindEngine.h - the search behind the find bar: plain text, whole word, regular
// expressions (matched line by line, so ^ and $ mean line start / end). No FLTK, so it
// is covered by tests/test_find.cxx. Positions are byte offsets, like Fl_Text_Buffer's.
#ifndef FIND_ENGINE_H
#define FIND_ENGINE_H

#include <cstddef>
#include <string>
#include <vector>

namespace FindEngine {

struct Options {
    bool match_case = false;
    bool whole_word = false;
    bool regex = false;
};

struct Match {
    int start = 0, end = 0;   // [start, end)
};

// All non-empty, non-overlapping matches of `query` in `text`, in order. An empty query gives
// no matches. Returns false (and sets *error) when a regular expression is invalid.
// `max` stops the scan early; *truncated tells whether it did.
bool find_all(const std::string& text, const std::string& query, const Options& opts,
              std::vector<Match>& out, std::string* error = nullptr,
              size_t max = 20000, bool* truncated = nullptr);

// The text that replaces `m` (found by find_all in `text`). In regex mode $1..$9, $& and $$
// are expanded; otherwise `replacement` is used literally.
std::string expand(const std::string& text, const Match& m, const std::string& query,
                   const std::string& replacement, const Options& opts);

// Replaces every match. `region_start`/`region_end` is the span of `text` that changed and
// `region_text` what to put there, so the caller can touch only that part of a big buffer.
// Returns the number of replacements (0: nothing changed); -1 for an invalid regex.
int replace_all(const std::string& text, const std::string& query, const std::string& replacement,
                const Options& opts, int& region_start, int& region_end, std::string& region_text,
                std::string* error = nullptr);

// Escapes regex metacharacters, for seeding the search box from a selection.
std::string escape_regex(const std::string& s);

}  // namespace FindEngine

#endif
