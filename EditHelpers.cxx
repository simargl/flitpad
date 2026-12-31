#include "EditHelpers.h"
#include "Highlighter.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <vector>

namespace EditHelpers {
namespace {

bool is_blank(char c) { return c == ' ' || c == '\t'; }

std::string leading_blanks(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && is_blank(s[i])) ++i;
    return s.substr(0, i);
}

std::vector<std::string> split_lines(const std::string& s) {
    std::vector<std::string> out;
    size_t b = 0;
    for (;;) {
        size_t e = s.find('\n', b);
        if (e == std::string::npos) { out.push_back(s.substr(b)); break; }
        out.push_back(s.substr(b, e - b));
        b = e + 1;
    }
    return out;
}

std::string join_lines(const std::vector<std::string>& v) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += '\n';
        out += v[i];
    }
    return out;
}

bool only_blanks(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i)
        if (!is_blank(s[i]) && s[i] != '\r') return false;
    return true;
}

int line_start_of(const std::string& d, int pos) {
    while (pos > 0 && d[pos - 1] != '\n') --pos;
    return pos;
}

int line_end_of(const std::string& d, int pos) {
    const int n = static_cast<int>(d.size());
    while (pos < n && d[pos] != '\n') ++pos;
    return pos;
}

struct Span {
    int a, b;   // first byte of the first line, end (before '\n') of the last line
    int s, e;   // selection (or caret), clamped
    int cursor;
};

Span line_span(const std::string& d, int s, int e, int cursor, bool has_sel) {
    const int n = static_cast<int>(d.size());
    Span sp;
    sp.cursor = std::min(std::max(cursor, 0), n);
    if (!has_sel) s = e = sp.cursor;
    s = std::min(std::max(s, 0), n);
    e = std::min(std::max(e, 0), n);
    if (e < s) std::swap(s, e);
    int last = e;
    if (has_sel && last > s && d[last - 1] == '\n') --last;   // selection ends at a line start
    sp.s = s;
    sp.e = e;
    sp.a = line_start_of(d, s);
    sp.b = line_end_of(d, last);
    return sp;
}

void shift_selection(RegionEdit& r, const Span& sp, bool has_sel, int shift) {
    r.cursor = sp.cursor + shift;
    if (has_sel) { r.sel_start = sp.s + shift; r.sel_end = sp.e + shift; }
}

}  // namespace

RegionEdit duplicate_lines(const std::string& doc, int s, int e, int cursor, bool has_sel) {
    RegionEdit r;
    Span sp = line_span(doc, s, e, cursor, has_sel);
    std::string block = doc.substr(sp.a, sp.b - sp.a);
    r.valid = true;
    r.start = r.end = sp.b;
    r.text = "\n" + block;
    shift_selection(r, sp, has_sel, static_cast<int>(block.size()) + 1);   // caret / selection move onto the copy
    return r;
}

RegionEdit delete_lines(const std::string& doc, int s, int e, int cursor, bool has_sel) {
    RegionEdit r;
    Span sp = line_span(doc, s, e, cursor, has_sel);
    r.valid = true;
    r.start = sp.a;
    r.end = sp.b;
    if (sp.b < static_cast<int>(doc.size())) r.end = sp.b + 1;       // take the line break with the line
    else if (sp.a > 0) r.start = sp.a - 1;                           // last line: take the break before it
    r.cursor = r.start;
    return r;
}

RegionEdit move_lines(const std::string& doc, int s, int e, int cursor, bool has_sel, bool up) {
    RegionEdit r;
    Span sp = line_span(doc, s, e, cursor, has_sel);
    const std::string block = doc.substr(sp.a, sp.b - sp.a);
    if (up) {
        if (sp.a == 0) return r;
        const int ps = line_start_of(doc, sp.a - 1);
        const std::string prev = doc.substr(ps, sp.a - 1 - ps);
        r.valid = true;
        r.start = ps;
        r.end = sp.b;
        r.text = block + "\n" + prev;
        shift_selection(r, sp, has_sel, -(static_cast<int>(prev.size()) + 1));
    } else {
        if (sp.b >= static_cast<int>(doc.size())) return r;
        const int ns = sp.b + 1, ne = line_end_of(doc, ns);
        const std::string next = doc.substr(ns, ne - ns);
        r.valid = true;
        r.start = sp.a;
        r.end = ne;
        r.text = next + "\n" + block;
        shift_selection(r, sp, has_sel, static_cast<int>(next.size()) + 1);
        // A selection that ends right after the block's line break ("select whole
        // lines") would land one past the end when the block becomes the last line.
        const int new_len = static_cast<int>(doc.size()) - (r.end - r.start) + static_cast<int>(r.text.size());
        r.cursor = std::min(r.cursor, new_len);
        if (has_sel) { r.sel_start = std::min(r.sel_start, new_len); r.sel_end = std::min(r.sel_end, new_len); }
    }
    return r;
}

NewlineEdit smart_newline(const std::string& lang, const std::string& before,
                          const std::string& after, int indent_width) {
    NewlineEdit r;
    const std::string indent = leading_blanks(before);

    if (lang == "Markdown") {
        std::string rest = before.substr(indent.size());
        std::string marker;      // text to repeat on the next line
        size_t content_at = 0;   // where the item's content starts in `rest`
        if (!rest.empty() && (rest[0] == '-' || rest[0] == '*' || rest[0] == '+') &&
            rest.size() > 1 && rest[1] == ' ') {
            marker = rest.substr(0, 2);
            content_at = 2;
            if (rest.size() >= 6 && rest[2] == '[' && (rest[3] == ' ' || rest[3] == 'x' || rest[3] == 'X') &&
                rest[4] == ']' && rest[5] == ' ') {
                marker += "[ ] ";
                content_at = 6;
            }
        } else if (!rest.empty() && std::isdigit(static_cast<unsigned char>(rest[0]))) {
            size_t k = 0;
            while (k < rest.size() && std::isdigit(static_cast<unsigned char>(rest[k])) && k < 9) ++k;
            if (k + 1 < rest.size() && (rest[k] == '.' || rest[k] == ')') && rest[k + 1] == ' ') {
                long num = std::atol(rest.substr(0, k).c_str()) + 1;
                marker = std::to_string(num) + rest.substr(k, 2);
                content_at = k + 2;
            }
        } else if (!rest.empty() && rest[0] == '>') {
            size_t k = 0;
            while (k < rest.size() && (rest[k] == '>' || rest[k] == ' ')) ++k;
            marker = rest.substr(0, k);
            if (marker.empty() || marker[marker.size() - 1] != ' ') marker += ' ';
            content_at = k;
        }
        if (!marker.empty()) {
            if (only_blanks(rest.substr(content_at))) {  // empty item: end the list
                r.delete_before = static_cast<int>(before.size());
                return r;
            }
            r.text = "\n" + indent + marker;
            return r;
        }
    }

    // trailing non-blank character before the cursor
    char last = 0;
    for (size_t i = before.size(); i > 0; --i) {
        if (!is_blank(before[i - 1]) && before[i - 1] != '\r') { last = before[i - 1]; break; }
    }
    bool extra = (last == '{' || last == '(' || last == '[');
    if (last == ':' && (lang == "Python" || lang == "Nim" || lang == "YAML")) extra = true;

    std::string unit = (indent.find('\t') != std::string::npos) ? std::string("\t")
                                                                 : std::string(indent_width > 0 ? indent_width : 4, ' ');
    r.text = "\n" + indent;
    if (extra) {
        r.text += unit;
        size_t a = 0;
        while (a < after.size() && is_blank(after[a])) ++a;
        char next = a < after.size() ? after[a] : 0;
        if ((last == '{' && next == '}') || (last == '(' && next == ')') || (last == '[' && next == ']')) {
            r.cursor_back = static_cast<int>(1 + indent.size());
            r.text += "\n" + indent;
        }
    }
    return r;
}

std::string indent_lines(const std::string& block, int width) {
    std::vector<std::string> v = split_lines(block);
    std::string pad(width > 0 ? width : 4, ' ');
    for (size_t i = 0; i < v.size(); ++i)
        if (!v[i].empty()) v[i] = pad + v[i];
    return join_lines(v);
}

std::string outdent_lines(const std::string& block, int width) {
    std::vector<std::string> v = split_lines(block);
    if (width <= 0) width = 4;
    for (size_t i = 0; i < v.size(); ++i) {
        std::string& l = v[i];
        if (!l.empty() && l[0] == '\t') { l.erase(0, 1); continue; }
        int k = 0;
        while (k < width && k < static_cast<int>(l.size()) && l[k] == ' ') ++k;
        l.erase(0, k);
    }
    return join_lines(v);
}

bool toggle_line_comments(const std::string& lang, const std::string& block, std::string& out, bool* all_commented) {
    const std::string p = Highlighter::line_comment_prefix(lang);
    if (p.empty()) return false;
    std::vector<std::string> v = split_lines(block);

    bool any = false, all = true;
    size_t min_indent = std::string::npos;
    for (size_t i = 0; i < v.size(); ++i) {
        if (only_blanks(v[i])) continue;
        any = true;
        size_t ind = leading_blanks(v[i]).size();
        if (ind < min_indent) min_indent = ind;
        if (v[i].compare(ind, p.size(), p) != 0) all = false;
    }
    if (!any) { out = block; if (all_commented) *all_commented = false; return true; }

    for (size_t i = 0; i < v.size(); ++i) {
        std::string& l = v[i];
        if (only_blanks(l)) continue;
        if (all) {
            size_t ind = leading_blanks(l).size();
            size_t len = p.size();
            if (ind + len < l.size() && l[ind + len] == ' ') ++len;
            l.erase(ind, len);
        } else {
            l.insert(min_indent, p + " ");
        }
    }
    out = join_lines(v);
    if (all_commented) *all_commented = all;
    return true;
}

}  // namespace EditHelpers

// ---------------------------------------------------------------------------
// auto-pairing and transforms
// ---------------------------------------------------------------------------

namespace EditHelpers {

namespace {
bool word_byte(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || (static_cast<unsigned char>(c) & 0x80);
}
bool space_or_end(char c) { return c == 0 || c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
}  // namespace

char closer_of(char o) {
    switch (o) {
        case '(': return ')';
        case '[': return ']';
        case '{': return '}';
        default: return o;   // quotes close with themselves
    }
}

PairAction auto_pair(const std::string& lang, char prev, char next, char typed, bool has_sel) {
    switch (typed) {
        case '(': case '[': case '{':
            if (has_sel) return PAIR_WRAP;
            if (space_or_end(next) || next == ')' || next == ']' || next == '}' || next == ',' || next == ';' ||
                next == '"' || next == '\'' || next == '`')
                return PAIR_INSERT;
            return PAIR_NONE;
        case ')': case ']': case '}':
            return (!has_sel && next == typed) ? PAIR_OVERTYPE : PAIR_NONE;
        case '"': case '\'': case '`': {
            if (typed == '\'' && (lang == "Plain Text" || lang == "Markdown")) return PAIR_NONE;   // apostrophes
            if (typed == '`' && lang != "Markdown" && lang != "JavaScript" && lang != "TypeScript" &&
                lang != "Shell" && lang != "Go" && lang != "SQL")
                return PAIR_NONE;
            if (has_sel) return PAIR_WRAP;
            if (next == typed) return PAIR_OVERTYPE;
            if (word_byte(prev) || word_byte(next) || prev == typed) return PAIR_NONE;   // it's, 'a, """
            if (!space_or_end(next) && next != ')' && next != ']' && next != '}' && next != ',' && next != ';') return PAIR_NONE;
            return PAIR_INSERT;
        }
        default:
            return PAIR_NONE;
    }
}

bool is_empty_pair(char prev, char next) {
    return (prev == '(' && next == ')') || (prev == '[' && next == ']') || (prev == '{' && next == '}') ||
           (prev == '"' && next == '"') || (prev == '\'' && next == '\'') || (prev == '`' && next == '`');
}

RegionEdit diff_edit(const std::string& a, const std::string& b, int cursor) {
    RegionEdit r;
    if (a == b) return r;
    size_t p = 0;
    while (p < a.size() && p < b.size() && a[p] == b[p]) ++p;
    size_t s = 0;
    while (s < a.size() - p && s < b.size() - p && a[a.size() - 1 - s] == b[b.size() - 1 - s]) ++s;
    r.valid = true;
    r.start = static_cast<int>(p);
    r.end = static_cast<int>(a.size() - s);
    r.text = b.substr(p, b.size() - s - p);
    const int delta = static_cast<int>(b.size()) - static_cast<int>(a.size());
    if (cursor <= r.start) r.cursor = cursor;
    else if (cursor >= r.end) r.cursor = cursor + delta;
    else r.cursor = r.start + static_cast<int>(r.text.size());
    if (r.cursor < 0) r.cursor = 0;
    if (r.cursor > static_cast<int>(b.size())) r.cursor = static_cast<int>(b.size());
    return r;
}

std::string trim_trailing_whitespace(const std::string& text) {
    std::vector<std::string> v = split_lines(text);
    for (size_t i = 0; i < v.size(); ++i) {
        std::string& l = v[i];
        const bool cr = !l.empty() && l[l.size() - 1] == '\r';
        if (cr) l.erase(l.size() - 1);
        size_t n = l.size();
        while (n > 0 && is_blank(l[n - 1])) --n;
        l.erase(n);
        if (cr) l += '\r';
    }
    return join_lines(v);
}

std::string indentation_to_spaces(const std::string& text, int width) {
    if (width <= 0) width = 4;
    std::vector<std::string> v = split_lines(text);
    for (size_t i = 0; i < v.size(); ++i) {
        std::string& l = v[i];
        size_t k = 0;
        std::string lead;
        while (k < l.size() && is_blank(l[k])) {
            if (l[k] == '\t') lead += std::string(static_cast<size_t>(width) - lead.size() % static_cast<size_t>(width), ' ');
            else lead += ' ';
            ++k;
        }
        l = lead + l.substr(k);
    }
    return join_lines(v);
}

std::string indentation_to_tabs(const std::string& text, int width) {
    if (width <= 0) width = 4;
    std::vector<std::string> v = split_lines(text);
    for (size_t i = 0; i < v.size(); ++i) {
        std::string& l = v[i];
        size_t k = 0, col = 0;
        while (k < l.size() && is_blank(l[k])) {
            if (l[k] == '\t') col += static_cast<size_t>(width) - col % static_cast<size_t>(width);
            else ++col;
            ++k;
        }
        if (k == 0) continue;
        l = std::string(col / static_cast<size_t>(width), '\t') + std::string(col % static_cast<size_t>(width), ' ') + l.substr(k);
    }
    return join_lines(v);
}

std::string sort_lines(const std::string& block, bool descending) {
    // a trailing newline stays a trailing newline
    const bool nl = !block.empty() && block[block.size() - 1] == '\n';
    std::vector<std::string> v = split_lines(nl ? block.substr(0, block.size() - 1) : block);
    std::stable_sort(v.begin(), v.end(), [descending](const std::string& x, const std::string& y) {
        std::string lx = x, ly = y;
        for (size_t i = 0; i < lx.size(); ++i) lx[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(lx[i])));
        for (size_t i = 0; i < ly.size(); ++i) ly[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(ly[i])));
        if (lx != ly) return descending ? lx > ly : lx < ly;
        return descending ? x > y : x < y;
    });
    return join_lines(v) + (nl ? "\n" : "");
}

std::string unique_lines(const std::string& block) {
    const bool nl = !block.empty() && block[block.size() - 1] == '\n';
    std::vector<std::string> v = split_lines(nl ? block.substr(0, block.size() - 1) : block), out;
    std::set<std::string> seen;
    for (size_t i = 0; i < v.size(); ++i)
        if (seen.insert(v[i]).second) out.push_back(v[i]);
    return join_lines(out) + (nl ? "\n" : "");
}

std::string change_case(const std::string& text, CaseMode mode) {
    std::string out = text;
    bool start = true;
    for (size_t i = 0; i < out.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(out[i]);
        if (c >= 0x80) { start = false; continue; }   // leave multi-byte text alone
        if (mode == CASE_UPPER) out[i] = static_cast<char>(std::toupper(c));
        else if (mode == CASE_LOWER) out[i] = static_cast<char>(std::tolower(c));
        else out[i] = static_cast<char>(start ? std::toupper(c) : std::tolower(c));
        start = !std::isalnum(c) && c != '\'' && c != '_';
    }
    return out;
}

RegionEdit join_selected_lines(const std::string& d, int sel_start, int sel_end, int cursor, bool has_sel) {
    RegionEdit r;
    const int n = static_cast<int>(d.size());
    int s = std::max(0, std::min(has_sel ? sel_start : cursor, n));
    int e = std::max(s, std::min(has_sel ? sel_end : cursor, n));
    if (has_sel && e > s && d[e - 1] == '\n') --e;
    const int a = line_start_of(d, s);
    int b = line_end_of(d, e);
    const bool single = line_end_of(d, a) == b;
    if (single) {
        if (b >= n) return r;                       // last line: nothing to join
        b = line_end_of(d, b + 1);
    }
    std::string block = d.substr(static_cast<size_t>(a), static_cast<size_t>(b - a)), out;
    std::vector<std::string> v = split_lines(block);
    int first_join = -1;
    for (size_t i = 0; i < v.size(); ++i) {
        std::string l = v[i];
        if (!l.empty() && l[l.size() - 1] == '\r') l.erase(l.size() - 1);
        if (i == 0) { out = l; continue; }
        size_t k = 0;
        while (k < l.size() && is_blank(l[k])) ++k;
        std::string rest = l.substr(k);
        while (!out.empty() && is_blank(out[out.size() - 1])) out.erase(out.size() - 1);
        if (first_join < 0) first_join = static_cast<int>(out.size());
        if (!rest.empty()) out += (out.empty() ? "" : " ") + rest;
    }
    r.valid = true;
    r.start = a;
    r.end = b;
    r.text = out;
    r.cursor = a + (first_join < 0 ? 0 : first_join);
    return r;
}

RegionEdit open_line(const std::string& lang, const std::string& d, int cursor, bool below, int indent_width) {
    RegionEdit r;
    const int n = static_cast<int>(d.size());
    cursor = std::max(0, std::min(cursor, n));
    const int a = line_start_of(d, cursor), b = line_end_of(d, cursor);
    const std::string line = d.substr(static_cast<size_t>(a), static_cast<size_t>(b - a));
    std::string indent = leading_blanks(line);
    r.valid = true;
    if (below) {
        NewlineEdit ne = smart_newline(lang, line, "", indent_width);
        std::string add = ne.text.substr(1);       // after the "\n"
        if (ne.delete_before) add = indent;          // an empty list item: just keep the indent
        r.start = r.end = b;
        r.text = "\n" + add;
        r.cursor = b + 1 + static_cast<int>(add.size());
    } else {
        r.start = r.end = a;
        r.text = indent + "\n";
        r.cursor = a + static_cast<int>(indent.size());
    }
    return r;
}

int word_left(const std::string& d, int pos) {
    pos = std::max(0, std::min(pos, static_cast<int>(d.size())));
    while (pos > 0 && (d[pos - 1] == ' ' || d[pos - 1] == '\t')) --pos;
    if (pos > 0 && d[pos - 1] == '\n') return pos - 1;
    if (pos > 0 && word_byte(d[pos - 1])) { while (pos > 0 && word_byte(d[pos - 1])) --pos; }
    else if (pos > 0) --pos;
    return pos;
}

int word_right(const std::string& d, int pos) {
    const int n = static_cast<int>(d.size());
    pos = std::max(0, std::min(pos, n));
    if (pos < n && d[pos] == '\n') return pos + 1;
    if (pos < n && word_byte(d[pos])) { while (pos < n && word_byte(d[pos])) ++pos; }
    else if (pos < n && d[pos] != ' ' && d[pos] != '\t') ++pos;
    while (pos < n && (d[pos] == ' ' || d[pos] == '\t')) ++pos;
    return pos;
}

}  // namespace EditHelpers
