#include "Completion.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace Completion {

bool is_word_byte(unsigned char c) { return std::isalnum(c) || c == '_' || c >= 0x80; }

static bool starts_with(const std::string& s, size_t at, const std::string& prefix, bool exact_case) {
    if (s.size() - at < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(s[at + i]), b = static_cast<unsigned char>(prefix[i]);
        if (exact_case ? a != b : std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

std::vector<std::string> candidates(const std::vector<std::string>& texts, int here, int typing_at,
                                    const std::string& prefix, const std::vector<std::string>& declared,
                                    size_t limit) {
    std::vector<std::string> out;
    if (prefix.empty()) return out;
    std::map<std::string, int> counts;
    for (size_t t = 0; t < texts.size(); ++t) {
        const std::string& text = texts[t];
        size_t i = 0;
        while (i < text.size()) {
            if (!is_word_byte(static_cast<unsigned char>(text[i]))) { ++i; continue; }
            size_t j = i;
            while (j < text.size() && is_word_byte(static_cast<unsigned char>(text[j]))) ++j;
            const bool being_typed = static_cast<int>(t) == here && static_cast<int>(i) == typing_at;
            if (!being_typed && j - i > prefix.size() && starts_with(text, i, prefix, false)) ++counts[text.substr(i, j - i)];
            i = j;
        }
    }
    const std::set<std::string> decl(declared.begin(), declared.end());
    struct Row { bool exact, is_decl; int count; std::string word; };
    std::vector<Row> rows;
    for (std::map<std::string, int>::const_iterator it = counts.begin(); it != counts.end(); ++it) {
        Row r = { starts_with(it->first, 0, prefix, true), decl.count(it->first) != 0, it->second, it->first };
        rows.push_back(r);
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        if (a.exact != b.exact) return a.exact;
        if (a.is_decl != b.is_decl) return a.is_decl;
        if (a.count != b.count) return a.count > b.count;
        if (a.word.size() != b.word.size()) return a.word.size() < b.word.size();
        return a.word < b.word;
    });
    for (size_t i = 0; i < rows.size() && out.size() < limit; ++i) out.push_back(rows[i].word);
    return out;
}

std::vector<std::string> narrow(const std::vector<std::string>& earlier, const std::string& prefix) {
    std::vector<std::string> exact, other;
    for (size_t i = 0; i < earlier.size(); ++i) {
        if (earlier[i].size() <= prefix.size() || !starts_with(earlier[i], 0, prefix, false)) continue;
        (starts_with(earlier[i], 0, prefix, true) ? exact : other).push_back(earlier[i]);
    }
    exact.insert(exact.end(), other.begin(), other.end());
    return exact;
}

}  // namespace Completion
