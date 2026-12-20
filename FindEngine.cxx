#include "FindEngine.h"

#include <cctype>
#include <exception>
#include <regex>

namespace FindEngine {
namespace {

const size_t MAX_REGEX_LINE = 10000;   // std::regex recurses per character: long lines could overflow the stack

bool is_word_byte(unsigned char c) { return std::isalnum(c) || c == '_' || c >= 0x80; }

bool boundary_ok(const std::string& t, size_t a, size_t b) {
    if (a > 0 && is_word_byte(static_cast<unsigned char>(t[a - 1])) && is_word_byte(static_cast<unsigned char>(t[a]))) return false;
    if (b < t.size() && b > 0 && is_word_byte(static_cast<unsigned char>(t[b])) && is_word_byte(static_cast<unsigned char>(t[b - 1]))) return false;
    return true;
}

std::string lower(const std::string& s) {
    std::string r = s;
    for (size_t i = 0; i < r.size(); ++i) r[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(r[i])));
    return r;
}

bool build_regex(const std::string& query, const Options& o, std::regex& re, std::string* error) {
    try {
        std::regex::flag_type f = std::regex::ECMAScript;
        if (!o.match_case) f |= std::regex::icase;
        re.assign(o.whole_word ? "\\b(?:" + query + ")\\b" : query, f);
        return true;
    } catch (const std::exception&) {
        if (error) *error = "Invalid regular expression";
        return false;
    }
}

bool find_plain(const std::string& text, const std::string& query, const Options& o,
                std::vector<Match>& out, size_t max, bool* truncated) {
    const std::string hay = o.match_case ? std::string() : lower(text);
    const std::string nd = o.match_case ? query : lower(query);
    const std::string& h = o.match_case ? text : hay;
    size_t pos = 0, hit;
    while ((hit = h.find(nd, pos)) != std::string::npos) {
        if (o.whole_word && !boundary_ok(text, hit, hit + nd.size())) { pos = hit + 1; continue; }
        if (out.size() >= max) { if (truncated) *truncated = true; break; }
        Match m;
        m.start = static_cast<int>(hit);
        m.end = static_cast<int>(hit + nd.size());
        out.push_back(m);
        pos = hit + nd.size();
    }
    return true;
}

bool find_regex(const std::string& text, const std::string& query, const Options& o,
                std::vector<Match>& out, std::string* error, size_t max, bool* truncated) {
    std::regex re;
    if (!build_regex(query, o, re, error)) return false;
    try {
        size_t ls = 0;
        while (ls <= text.size()) {
            size_t le = text.find('\n', ls);
            if (le == std::string::npos) le = text.size();
            if (le - ls <= MAX_REGEX_LINE && le > ls) {
                const char* b = text.data() + ls;
                const char* e = text.data() + le;
                for (std::cregex_iterator it(b, e, re), end; it != end; ++it) {
                    if (it->length() == 0) continue;
                    if (out.size() >= max) { if (truncated) *truncated = true; return true; }
                    Match m;
                    m.start = static_cast<int>(ls + static_cast<size_t>(it->position()));
                    m.end = m.start + static_cast<int>(it->length());
                    out.push_back(m);
                }
            }
            if (le >= text.size()) break;
            ls = le + 1;
        }
    } catch (const std::exception&) {
        if (error) *error = "Pattern too complex";
        return false;
    }
    return true;
}

}  // namespace

bool find_all(const std::string& text, const std::string& query, const Options& opts,
              std::vector<Match>& out, std::string* error, size_t max, bool* truncated) {
    out.clear();
    if (truncated) *truncated = false;
    if (error) error->clear();
    if (query.empty()) return true;
    return opts.regex ? find_regex(text, query, opts, out, error, max, truncated)
                      : find_plain(text, query, opts, out, max, truncated);
}

std::string expand(const std::string& text, const Match& m, const std::string& query,
                   const std::string& replacement, const Options& opts) {
    if (!opts.regex) return replacement;
    std::regex re;
    if (!build_regex(query, opts, re, nullptr)) return replacement;
    try {
        const size_t s = static_cast<size_t>(m.start);
        size_t le = text.find('\n', s);
        if (le == std::string::npos) le = text.size();
        const size_t ls = (s == 0) ? 0 : text.rfind('\n', s - 1) + 1;   // rfind gives npos+1 == 0 when there is none
        if (le - ls > MAX_REGEX_LINE) return replacement;
        std::cmatch cm;
        // The line is searched from its own start so ^ and \b see the right context.
        if (!std::regex_search(text.data() + ls, text.data() + le, cm, re)) return replacement;
        for (std::cregex_iterator it(text.data() + ls, text.data() + le, re), end; it != end; ++it)
            if (it->length() > 0 && ls + static_cast<size_t>(it->position()) == s) return it->format(replacement);
    } catch (const std::exception&) {
    }
    return replacement;
}

int replace_all(const std::string& text, const std::string& query, const std::string& replacement,
                const Options& opts, int& region_start, int& region_end, std::string& region_text,
                std::string* error) {
    std::vector<Match> ms;
    if (!find_all(text, query, opts, ms, error, static_cast<size_t>(-1), nullptr)) return -1;
    region_start = region_end = 0;
    region_text.clear();
    if (ms.empty()) return 0;
    region_start = ms.front().start;
    region_end = ms.back().end;
    size_t pos = static_cast<size_t>(region_start);
    for (size_t i = 0; i < ms.size(); ++i) {
        region_text.append(text, pos, static_cast<size_t>(ms[i].start) - pos);
        region_text += expand(text, ms[i], query, replacement, opts);
        pos = static_cast<size_t>(ms[i].end);
    }
    return static_cast<int>(ms.size());
}

std::string escape_regex(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        if (std::string("\\^$.*+?()[]{}|/").find(s[i]) != std::string::npos) r += '\\';
        r += s[i];
    }
    return r;
}

}  // namespace FindEngine
