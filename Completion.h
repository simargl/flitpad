// Completion.h - the words behind auto-complete: the names found in all open files that start with what
// is typed before the caret. No FLTK; covered by tests/test_completion.cxx.
#ifndef COMPLETION_H
#define COMPLETION_H

#include <cstddef>
#include <string>
#include <vector>

namespace Completion {

bool is_word_byte(unsigned char c);   // letters, digits, '_' and non-ASCII bytes

// Words longer than `prefix` that start with it (case-insensitively), best first: an exact-case match
// before a different-case one, then names declared somewhere (`declared`: functions, classes ...), then
// the more frequent, then the shorter, then alphabetical. `texts` are the open files; the word being
// typed in texts[here] (it starts at byte `typing_at`) does not count. At most `limit` are returned.
std::vector<std::string> candidates(const std::vector<std::string>& texts, int here, int typing_at,
                                    const std::string& prefix, const std::vector<std::string>& declared,
                                    size_t limit = 200);

// Keeps the entries of an earlier result that still match a longer `prefix`, in the same order
// (exact-case matches first).
std::vector<std::string> narrow(const std::vector<std::string>& earlier, const std::string& prefix);

}  // namespace Completion

#endif
