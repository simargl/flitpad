#include "Fuzzy.h"

#include <cctype>

#include <algorithm>
#include <cstring>

namespace Fuzzy {

namespace {

char lower_c(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
bool is_sep(char c) { return c == '/' || c == '\\' || c == '_' || c == '-' || c == '.' || c == ' ' || c == ':'; }

std::string lower_s(const std::string& s) {
    std::string r = s;
    for (size_t i = 0; i < r.size(); ++i) r[i] = lower_c(r[i]);
    return r;
}

// ---------------------------------------------------------------------------
// symbol scanning helpers
// ---------------------------------------------------------------------------

bool is_id(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' ||
           (static_cast<unsigned char>(c) >= 0x80);
}

void skip_ws(const std::string& s, size_t& i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
}

// Consumes the word `w` if it is there as a whole word, and the blanks after it.
bool eat(const std::string& s, size_t& i, const char* w) {
    const size_t n = std::strlen(w);
    if (i > s.size() || s.compare(i, n, w) != 0) return false;
    if (i + n < s.size() && is_id(s[i + n])) return false;
    i += n;
    skip_ws(s, i);
    return true;
}

bool eat_any(const std::string& s, size_t& i, const char* const* words) {
    for (; *words; ++words)
        if (eat(s, i, *words)) return true;
    return false;
}

std::string ident(const std::string& s, size_t& i, bool scoped = false) {
    const size_t b = i;
    while (i < s.size() && (is_id(s[i]) || (scoped && (s[i] == ':' || s[i] == '~' || s[i] == '.')))) ++i;
    return s.substr(b, i - b);
}

std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r')) --e;
    return s.substr(b, e - b);
}

bool one_of(const std::string& w, const char* const* list) {
    for (; *list; ++list)
        if (w == *list) return true;
    return false;
}

const char* const NOT_A_FUNCTION[] = {"if", "for", "while", "switch", "return", "sizeof", "catch", "else", "do",
                                      "defined", "__attribute__", "case", "new", "delete", "throw", "using",
                                      "typedef", "goto", "elif", "foreach", "lock", "synchronized", "function",
                                      "typeof", "alignof", "static_assert", "assert", "await", nullptr};

struct Hit {
    std::string name, kind;
};

// ---- per-language rules; each gets the line without its '\r' and returns true on a hit ----

// Languages that declare things with a keyword in front of the name: "def name", "class Name" ...
// `mods` are skipped first; a hit needs one of `fns` (-> "fn") or `types` (-> "class" / "type").
bool keyword_rule(const char* const* mods, const char* const* fns, const char* const* types, const std::string& s,
                  size_t i, Hit& h, bool ci = false) {
    const std::string l = ci ? lower_s(s) : s;
    while (eat_any(l, i, mods)) {}
    size_t j = i;
    if (eat(l, j, "class")) {                                 // Swift: class func
        size_t k = j;
        if (eat_any(l, k, fns)) i = j;
    }
    if (eat_any(l, i, fns)) {
        if (i < s.size() && s[i] == '<') {                    // Kotlin: fun <T> name
            const size_t e = s.find('>', i);
            if (e != std::string::npos) { i = e + 1; skip_ws(s, i); }
        }
        h.kind = "fn";
    } else {
        const char* const* t = types;
        bool found = false;
        for (; *t; ++t) {
            if (eat(l, i, *t)) {
                found = true;
                h.kind = (std::strcmp(*t, "class") == 0 || std::strcmp(*t, "object") == 0 || std::strcmp(*t, "struct") == 0 ||
                          std::strcmp(*t, "module") == 0 || std::strcmp(*t, "package") == 0 || std::strcmp(*t, "trait") == 0)
                             ? "class" : "type";
                break;
            }
        }
        if (!found) return false;
    }
    h.name = ident(s, i, true);
    if (ci) {   // PowerShell: Get-Thing
        while (i < s.size() && s[i] == '-') { ++i; h.name += "-" + ident(s, i); }
    }
    return !h.name.empty();
}

bool haskell_rule(const std::string& s, size_t indent, Hit& h) {
    if (indent != 0) return false;
    size_t i = 0;
    static const char* const kw[] = {"data", "newtype", "type", "class", nullptr};
    for (const char* const* k = kw; *k; ++k) {
        if (eat(s, i, *k)) {
            if (std::strcmp(*k, "type") == 0) eat(s, i, "family");
            h.name = ident(s, i);
            h.kind = std::strcmp(*k, "class") == 0 ? "class" : "type";
            return !h.name.empty() && is_upper(h.name[0]);
        }
    }
    if (is_lower(s[0]) || s[0] == '_') {                     // "name :: Type" at the left margin
        while (i < s.size() && (is_id(s[i]) || s[i] == '\'')) ++i;
        h.name = s.substr(0, i);
        skip_ws(s, i);
        if (i + 1 < s.size() && s[i] == ':' && s[i + 1] == ':') { h.kind = "fn"; return true; }
    }
    return false;
}

bool r_rule(const std::string& s, size_t indent, Hit& h) {
    if (indent != 0) return false;
    size_t i = 0;
    while (i < s.size() && (is_id(s[i]) || s[i] == '.')) ++i;
    if (i == 0) return false;
    h.name = s.substr(0, i);
    skip_ws(s, i);
    if (s.compare(i, 2, "<-") == 0) i += 2;
    else if (i < s.size() && s[i] == '=') ++i;
    else return false;
    skip_ws(s, i);
    h.kind = "fn";
    return s.compare(i, 8, "function") == 0;
}

bool objc_rule(const std::string& s, size_t i, Hit& h) {
    static const char* const at[] = {"@interface", "@implementation", "@protocol", nullptr};
    for (const char* const* k = at; *k; ++k) {
        if (s.compare(i, std::strlen(*k), *k) == 0) {
            i += std::strlen(*k);
            skip_ws(s, i);
            h.name = ident(s, i);
            h.kind = "class";
            return !h.name.empty();
        }
    }
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) {      // - (void)doThing:(int)x
        ++i;
        skip_ws(s, i);
        if (i < s.size() && s[i] == '(') {
            const size_t e = s.find(')', i);
            if (e == std::string::npos) return false;
            i = e + 1;
            skip_ws(s, i);
            h.name = ident(s, i);
            h.kind = "method";
            return !h.name.empty();
        }
    }
    return false;
}


bool python_rule(const std::string& s, size_t i, Hit& h) {
    eat(s, i, "async");
    if (eat(s, i, "def")) { h.kind = "fn"; }
    else if (eat(s, i, "class")) { h.kind = "class"; }
    else return false;
    h.name = ident(s, i);
    return !h.name.empty();
}

bool js_rule(const std::string& s, size_t i, size_t indent, Hit& h) {
    const std::string t = s.substr(i);
    const size_t start = i;
    eat(s, i, "export"); eat(s, i, "default"); eat(s, i, "declare"); eat(s, i, "abstract");
    const size_t after_mods = i;
    eat(s, i, "async");
    if (eat(s, i, "function")) {
        if (i < s.size() && s[i] == '*') { ++i; skip_ws(s, i); }
        h.kind = "fn"; h.name = ident(s, i);
        return !h.name.empty();
    }
    i = after_mods;
    static const char* const type_kw[] = {"class", "interface", "enum", "namespace", "type", "module", nullptr};
    for (const char* const* k = type_kw; *k; ++k) {
        size_t j = i;
        if (eat(s, j, *k)) {
            h.name = ident(s, j);
            if (h.name.empty()) return false;
            if (std::strcmp(*k, "type") == 0 && (j >= s.size() || (s[j] != '=' && s[j] != '<' && s[j] != ' ')))
                return false;
            h.kind = std::strcmp(*k, "class") == 0 ? "class" : "type";
            return true;
        }
    }
    if (eat(s, i, "const") || eat(s, i, "let") || eat(s, i, "var")) {
        h.name = ident(s, i);
        if (h.name.empty()) return false;
        const std::string rest = s.substr(i);
        if (rest.find("=>") != std::string::npos || rest.find("function") != std::string::npos) { h.kind = "fn"; return true; }
        return false;
    }
    // class member: "name(args) {" (optionally with static/async/get/set/visibility in front)
    if (indent > 0 && indent <= 8 && !t.empty() && t[t.size() - 1] == '{') {
        i = start;
        static const char* const mods[] = {"static", "async", "get", "set", "public", "private", "protected", "readonly", nullptr};
        while (eat_any(s, i, mods)) {}
        if (i < s.size() && s[i] == '*') { ++i; skip_ws(s, i); }
        const std::string name = ident(s, i);
        skip_ws(s, i);
        if (!name.empty() && i < s.size() && s[i] == '(' && !one_of(name, NOT_A_FUNCTION)) {
            h.name = name; h.kind = "method";
            return true;
        }
    }
    return false;
}

bool rust_rule(const std::string& s, size_t i, Hit& h) {
    if (eat(s, i, "pub")) {
        if (i < s.size() && s[i] == '(') {
            size_t c = s.find(')', i);
            if (c == std::string::npos) return false;
            i = c + 1; skip_ws(s, i);
        }
    }
    static const char* const mods[] = {"async", "const", "unsafe", "extern", nullptr};
    while (eat_any(s, i, mods)) {
        if (i < s.size() && s[i] == '"') {   // extern "C"
            size_t c = s.find('"', i + 1);
            if (c == std::string::npos) return false;
            i = c + 1; skip_ws(s, i);
        }
    }
    if (eat(s, i, "fn")) { h.kind = "fn"; h.name = ident(s, i); return !h.name.empty(); }
    static const char* const kinds[] = {"struct", "enum", "trait", "mod", "type", "union", nullptr};
    for (const char* const* k = kinds; *k; ++k)
        if (eat(s, i, *k)) { h.kind = (std::strcmp(*k, "struct") == 0 || std::strcmp(*k, "enum") == 0 || std::strcmp(*k, "trait") == 0) ? "class" : "type"; h.name = ident(s, i); return !h.name.empty(); }
    if (eat(s, i, "impl")) {
        size_t e = s.find('{', i);
        h.name = "impl " + trim(s.substr(i, e == std::string::npos ? std::string::npos : e - i));
        h.kind = "class";
        return h.name.size() > 5;
    }
    return false;
}

bool go_rule(const std::string& s, size_t i, size_t indent, Hit& h) {
    if (indent != 0) return false;
    if (eat(s, i, "func")) {
        if (i < s.size() && s[i] == '(') {
            size_t c = s.find(')', i);
            if (c == std::string::npos) return false;
            i = c + 1; skip_ws(s, i);
        }
        h.kind = "fn"; h.name = ident(s, i);
        return !h.name.empty();
    }
    if (eat(s, i, "type")) { h.kind = "type"; h.name = ident(s, i); return !h.name.empty(); }
    return false;
}

// C, C++, and the Java-like languages
bool clike_rule(const std::string& lang, const std::string& s, size_t indent, Hit& h) {
    size_t i = indent;
    if (i >= s.size() || s[i] == '#' || s[i] == '}' || s[i] == '{' || s[i] == '/' || s[i] == '*') return false;
    const bool java_like = (lang == "Java" || lang == "C#" || lang == "Vala" || lang == "PHP");
    const size_t first = i;

    // modifiers
    static const char* const mods[] = {"public", "private", "protected", "internal", "static", "abstract", "final", "sealed",
                                       "partial", "export", "inline", "virtual", "override", "extern", "async", "synchronized",
                                       "unsafe", "readonly", "constexpr", "friend", "explicit", "template", nullptr};
    size_t j = i;
    if (!(lang == "C" || lang == "C++")) {
        while (eat_any(s, j, mods)) {}
    } else if (indent == 0) {
        while (eat_any(s, j, mods)) {}
    }
    static const char* const type_kw[] = {"class", "struct", "enum", "interface", "namespace", "union", "record", "trait", nullptr};
    for (const char* const* k = type_kw; *k; ++k) {
        size_t m = j;
        if (eat(s, m, *k)) {
            if (std::strcmp(*k, "enum") == 0 || std::strcmp(*k, "struct") == 0 || std::strcmp(*k, "class") == 0) {
                size_t m2 = m;
                if (!eat(s, m2, "class")) eat(s, m2, "struct");   // enum class X
                m = m2;
            }
            const std::string name = ident(s, m, true);
            if (name.empty()) return false;
            const std::string rest = trim(s.substr(m));
            if (!rest.empty() && rest[rest.size() - 1] == ';' && rest.find('{') == std::string::npos) return false;   // forward declaration
            h.name = name;
            h.kind = (std::strcmp(*k, "namespace") == 0) ? "type" : "class";
            return true;
        }
    }

    // function / method definition
    if (!java_like && indent > 0) return false;                  // C/C++: only top-level definitions
    if (java_like && indent > 8) return false;
    const std::string line = s.substr(first);
    const size_t paren = line.find('(');
    if (paren == std::string::npos || paren == 0) return false;
    if (line.find('=') < paren) return false;                    // initializer / assignment
    if (!java_like) {
        const size_t semi = line.find(';');
        if (semi != std::string::npos && line.find('{') == std::string::npos) return false;   // prototype / call
    }
    if (line.find(';') != std::string::npos && (line.find('{') == std::string::npos || line.find(';') < line.find('{'))) return false;
    size_t e = paren;
    while (e > 0 && (line[e - 1] == ' ' || line[e - 1] == '\t')) --e;
    size_t b = e;
    while (b > 0 && (is_id(line[b - 1]) || line[b - 1] == ':' || line[b - 1] == '~' || line[b - 1] == '.')) --b;
    if (b == e) return false;
    const std::string name = line.substr(b, e - b);
    const std::string first_word = [&]() { size_t k = 0; return ident(line, k); }();
    if (one_of(name, NOT_A_FUNCTION) || one_of(first_word, NOT_A_FUNCTION)) return false;
    if (b == 0 && !(lang == "PHP")) return false;                // "foo(...)": a call, not a definition (needs a return type)
    if (lang == "PHP") {
        size_t k = 0;
        if (!eat(line, k, "function") && !eat(line, k, "public") && !eat(line, k, "private") && !eat(line, k, "protected") && !eat(line, k, "static")) return false;
    }
    h.name = name;
    h.kind = indent == 0 ? "fn" : "method";
    return true;
}

bool shell_rule(const std::string& s, size_t i, Hit& h) {
    if (eat(s, i, "function")) {
        h.name = ident(s, i, true);
        h.kind = "fn";
        return !h.name.empty();
    }
    const std::string name = ident(s, i);
    skip_ws(s, i);
    if (!name.empty() && i + 1 < s.size() && s[i] == '(' && s[i + 1] == ')') { h.name = name; h.kind = "fn"; return true; }
    return false;
}

bool makefile_rule(const std::string& s, Hit& h) {
    if (s.empty() || s[0] == '\t' || s[0] == '#' || s[0] == ' ' || s[0] == '.') return false;
    size_t colon = s.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    if (colon + 1 < s.size() && s[colon + 1] == '=') return false;
    if (s.find('=') != std::string::npos && s.find('=') < colon) return false;
    std::string target = trim(s.substr(0, colon));
    size_t sp = target.find(' ');
    if (sp != std::string::npos) target = target.substr(0, sp);
    if (target.empty() || target.find('$') != std::string::npos || target.find('%') != std::string::npos) return false;
    h.name = target; h.kind = "target";
    return true;
}

bool sql_rule(const std::string& s, size_t i, Hit& h) {
    const std::string l = lower_s(s);
    if (!eat(l, i, "create")) return false;
    eat(l, i, "or"); eat(l, i, "replace"); eat(l, i, "unique"); eat(l, i, "temporary"); eat(l, i, "temp");
    static const char* const kinds[] = {"table", "view", "function", "procedure", "index", "trigger", "type", nullptr};
    if (!eat_any(l, i, kinds)) return false;
    if (eat(l, i, "if")) { eat(l, i, "not"); eat(l, i, "exists"); }
    const size_t name_at = i;
    const size_t name_len = ident(l, i, true).size();
    h.name = s.substr(name_at, name_len);
    h.kind = "type";
    return !h.name.empty();
}

bool nim_zig_rule(const std::string& lang, const std::string& s, size_t i, Hit& h) {
    if (lang == "Zig") {
        eat(s, i, "pub");
        if (eat(s, i, "fn")) { h.kind = "fn"; h.name = ident(s, i); return !h.name.empty(); }
        if (eat(s, i, "const")) {
            h.name = ident(s, i);
            if (h.name.empty()) return false;
            const std::string rest = s.substr(i);
            if (rest.find("struct") != std::string::npos || rest.find("enum") != std::string::npos || rest.find("union") != std::string::npos) { h.kind = "class"; return true; }
        }
        return false;
    }
    static const char* const kinds[] = {"proc", "func", "method", "iterator", "template", "macro", "converter", nullptr};
    if (eat_any(s, i, kinds)) { h.kind = "fn"; h.name = ident(s, i); if (i < s.size() && s[i] == '*') {} return !h.name.empty(); }
    if (eat(s, i, "type")) { h.kind = "type"; h.name = ident(s, i); return !h.name.empty(); }
    return false;
}

}  // namespace

// ---------------------------------------------------------------------------

int score(const std::string& query, const std::string& text, std::vector<int>* positions) {
    if (positions) positions->clear();
    if (query.empty()) return 0;
    const size_t n = text.size(), m = query.size();
    if (m > n) return -1;

    // cheap reject: is it a subsequence at all?
    {
        size_t j = 0;
        for (size_t i = 0; i < n && j < m; ++i)
            if (lower_c(text[i]) == lower_c(query[j])) ++j;
        if (j < m) return -1;
    }

    const int NEG = -1000000;
    std::vector<int> p(m, 0);
    int s = 0;

    if (n <= 400 && m <= 40) {
        // best[i*n + j]: best score with query[i] matched at text[j]; par[] remembers where query[i-1] was
        std::vector<int> best(m * n, NEG), par(m * n, -1);
        for (size_t i = 0; i < m; ++i) {
            int run = NEG, run_k = -1;   // max over k <= j-2 of best[i-1][k] - (j-1-k): the best non-adjacent predecessor
            for (size_t j = 0; j < n; ++j) {
                if (i > 0 && j >= 2) {
                    if (run > NEG / 2) --run;
                    const int c = best[(i - 1) * n + (j - 2)];
                    if (c > NEG / 2 && c - 1 > run) { run = c - 1; run_k = static_cast<int>(j) - 2; }
                }
                if (lower_c(text[j]) != lower_c(query[i])) continue;
                int cand = NEG, pk = -1;
                if (i == 0) {
                    cand = -static_cast<int>(std::min<size_t>(j, 15));
                } else {
                    if (run > NEG / 2) { cand = run; pk = run_k; }
                    if (j >= 1) {
                        const int c = best[(i - 1) * n + (j - 1)];
                        if (c > NEG / 2 && c + 16 > cand) { cand = c + 16; pk = static_cast<int>(j) - 1; }   // consecutive
                    }
                }
                if (cand <= NEG / 2) continue;
                const bool boundary = j == 0 || is_sep(text[j - 1]) || (is_lower(text[j - 1]) && is_upper(text[j]));
                cand += 16 + (boundary ? 10 : 0) + (text[j] == query[i] ? 1 : 0);
                best[i * n + j] = cand;
                par[i * n + j] = pk;
            }
        }
        int best_j = -1, best_s = NEG;
        for (size_t j = 0; j < n; ++j)
            if (best[(m - 1) * n + j] > best_s) { best_s = best[(m - 1) * n + j]; best_j = static_cast<int>(j); }
        if (best_j < 0) return -1;
        s = best_s;
        int j = best_j;
        for (size_t i = m; i-- > 0;) {
            p[i] = j;
            j = par[i * n + static_cast<size_t>(j)];
        }
    } else {
        // long text: greedy forward, then tighten from the back
        size_t j = 0;
        for (size_t i = 0; i < n && j < m; ++i)
            if (lower_c(text[i]) == lower_c(query[j])) p[j++] = static_cast<int>(i);
        size_t qi = m, ti = static_cast<size_t>(p[m - 1]) + 1;
        while (qi > 0) {
            --ti;
            if (lower_c(text[ti]) == lower_c(query[qi - 1])) { p[qi - 1] = static_cast<int>(ti); --qi; }
        }
        for (size_t k = 0; k < m; ++k) {
            s += 16;
            if (k > 0) s += (p[k] == p[k - 1] + 1) ? 16 : -std::min(p[k] - p[k - 1] - 1, 8);
        }
        s -= std::min(p[0], 15);
    }

    const size_t slash = text.find_last_of("/\\");
    const size_t base = slash == std::string::npos ? 0 : slash + 1;
    if (static_cast<size_t>(p[0]) >= base) s += 20;                  // all of it inside the file name
    if (static_cast<size_t>(p[0]) == base) s += 10;                  // ... starting at its first letter
    if (n - base == m && lower_s(text.substr(base)) == lower_s(query)) s += 100;   // the file name itself
    {   // the query written out in one piece, ending where a word ends ("ISO-8859-1" beats "ISO-8859-14")
        const std::string lt = lower_s(text), lq = lower_s(query);
        for (size_t at = lt.find(lq); at != std::string::npos; at = lt.find(lq, at + 1)) {
            const size_t end = at + m;
            const bool word_end = end >= n || !std::isalnum(static_cast<unsigned char>(text[end]));
            if (word_end) { s += 12; break; }
        }
    }
    s -= static_cast<int>((n - base) / 8);                           // shorter names first, all else equal

    if (positions) *positions = p;
    return std::max(s, 0);
}

std::vector<Symbol> find_symbols(const std::string& lang, const std::string& text, size_t max_symbols) {
    std::vector<Symbol> out;
    if (lang == "Plain Text" || lang == "JSON" || lang == "CSS" || lang == "HTML") return out;

    const bool is_c = (lang == "C" || lang == "C++" || lang == "Java" || lang == "C#" || lang == "Vala" || lang == "PHP");
    const bool is_js = (lang == "JavaScript" || lang == "TypeScript");

    int line_no = 0;
    bool in_fence = false;
    size_t pos = 0;
    while (pos <= text.size() && out.size() < max_symbols) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string s = text.substr(pos, eol - pos);
        if (!s.empty() && s[s.size() - 1] == '\r') s.erase(s.size() - 1);

        if (s.size() <= 400 && !s.empty()) {
            size_t indent = 0;
            while (indent < s.size() && (s[indent] == ' ' || s[indent] == '\t')) ++indent;
            Hit h;
            bool hit = false;
            if (lang == "Markdown") {
                if (s.compare(0, 3, "```") == 0 || s.compare(0, 3, "~~~") == 0) in_fence = !in_fence;
                if (!in_fence && s[0] == '#') {
                    size_t k = 0;
                    while (k < s.size() && s[k] == '#') ++k;
                    if (k <= 6 && k < s.size() && s[k] == ' ') {
                        h.name = trim(s.substr(k)); h.kind = std::string(k, '#'); hit = !h.name.empty();
                    }
                }
            } else if (lang == "Python") hit = python_rule(s, indent, h);
            else if (is_js) hit = js_rule(s, indent, indent, h);
            else if (lang == "Rust") hit = rust_rule(s, indent, h);
            else if (lang == "Go") hit = go_rule(s, indent, indent, h);
            else if (is_c) hit = clike_rule(lang, s, indent, h);
            else if (lang == "Shell Script") hit = shell_rule(s, indent, h);
            else if (lang == "Makefile") hit = makefile_rule(s, h);
            else if (lang == "SQL") hit = sql_rule(s, indent, h);
            else if (lang == "Zig" || lang == "Nim") hit = nim_zig_rule(lang, s, indent, h);
            else if (lang == "Ruby") {
                static const char* const mods[] = {nullptr}, *const fns[] = {"def", nullptr}, *const ts[] = {"class", "module", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Perl") {
                static const char* const mods[] = {nullptr}, *const fns[] = {"sub", nullptr}, *const ts[] = {"package", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Lua") {
                static const char* const mods[] = {"local", nullptr}, *const fns[] = {"function", nullptr}, *const ts[] = {nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Kotlin") {
                static const char* const mods[] = {"public", "private", "protected", "internal", "override", "open", "abstract", "final", "suspend", "inline", "data", "sealed", "enum", "annotation", "companion", "operator", "infix", "tailrec", "const", "lateinit", "external", "expect", "actual", nullptr},
                    *const fns[] = {"fun", nullptr}, *const ts[] = {"class", "object", "interface", "typealias", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Swift") {
                static const char* const mods[] = {"public", "private", "fileprivate", "internal", "open", "final", "static", "override", "mutating", "nonmutating", "convenience", "required", "lazy", "indirect", nullptr},
                    *const fns[] = {"func", nullptr}, *const ts[] = {"class", "struct", "enum", "protocol", "extension", "actor", "typealias", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Dart") {
                static const char* const mods[] = {"abstract", "base", "sealed", "final", "interface", nullptr},
                    *const fns[] = {nullptr}, *const ts[] = {"class", "mixin", "enum", "extension", "typedef", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Scala") {
                static const char* const mods[] = {"private", "protected", "override", "final", "implicit", "lazy", "sealed", "abstract", "case", "inline", "given", nullptr},
                    *const fns[] = {"def", nullptr}, *const ts[] = {"class", "object", "trait", "enum", "type", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Groovy") {
                static const char* const mods[] = {"public", "private", "protected", "static", "final", "abstract", "synchronized", nullptr},
                    *const fns[] = {"def", nullptr}, *const ts[] = {"class", "interface", "trait", "enum", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "PowerShell") {
                static const char* const mods[] = {nullptr}, *const fns[] = {"function", "filter", nullptr}, *const ts[] = {"class", "enum", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h, true);
            } else if (lang == "Julia") {
                static const char* const mods[] = {"mutable", "abstract", "primitive", nullptr},
                    *const fns[] = {"function", "macro", nullptr}, *const ts[] = {"struct", "module", "type", nullptr};
                hit = keyword_rule(mods, fns, ts, s, indent, h);
            } else if (lang == "Haskell") hit = haskell_rule(s, indent, h);
            else if (lang == "R") hit = r_rule(s, indent, h);
            else if (lang == "Objective-C") hit = objc_rule(s, indent, h) || clike_rule("C", s, indent, h);
            else if (lang == "Batch") {
                if (s[0] == ':' && s.size() > 1 && is_id(s[1])) { size_t i = 1; h.name = ident(s, i); h.kind = "fn"; hit = true; }
            } else if (lang == "CMake") {
                const std::string l = lower_s(s);
                size_t i = indent;
                if ((eat(l, i, "function") || eat(l, i, "macro")) && i < l.size() && l[i] == '(') {
                    ++i; skip_ws(s, i);
                    h.name = ident(s, i); h.kind = "fn"; hit = !h.name.empty();
                }
            } else if (lang == "TOML" || lang == "INI") {
                if (s[0] == '[') {
                    size_t c = s.find(']');
                    if (c != std::string::npos) { h.name = s.substr(1, c - 1); if (!h.name.empty() && h.name[0] == '[') h.name.erase(0, 1); h.kind = "§"; hit = !h.name.empty(); }
                }
            } else if (lang == "YAML") {
                if (indent == 0 && is_id(s[0])) {
                    size_t i = 0;
                    std::string key = ident(s, i);
                    while (i < s.size() && s[i] == '-') { ++i; key += "-" + ident(s, i); }
                    if (i < s.size() && s[i] == ':' && !key.empty()) { h.name = key; h.kind = "key"; hit = true; }
                }
            } else if (lang == "Diff") {
                if (s.compare(0, 11, "diff --git ") == 0) {
                    size_t b = s.rfind(" b/");
                    h.name = b == std::string::npos ? s.substr(11) : s.substr(b + 3);
                    h.kind = "file"; hit = true;
                }
            }
            if (hit) {
                Symbol sym;
                sym.line = line_no; sym.name = h.name; sym.kind = h.kind;
                out.push_back(sym);
            }
        }
        ++line_no;
        if (eol >= text.size()) break;
        pos = eol + 1;
    }
    return out;
}

int symbol_at_line(const std::vector<Symbol>& symbols, int line0) {
    int best = -1;
    for (size_t i = 0; i < symbols.size(); ++i) {
        if (symbols[i].line <= line0) best = static_cast<int>(i);
        else break;
    }
    return best;
}

}  // namespace Fuzzy
