#include "../FindEngine.h"
#include <cstdio>
#include <string>

using namespace FindEngine;

static int g_total = 0, g_fail = 0;
#define CHECK(c) do { ++g_total; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::vector<Match> run(const std::string& t, const std::string& q, Options o, bool* ok = nullptr, std::string* err = nullptr) {
    std::vector<Match> v;
    bool r = find_all(t, q, o, v, err);
    if (ok) *ok = r;
    return v;
}

int main() {
    Options o;
    // plain, case
    CHECK(run("Foo foo FOO", "foo", o).size() == 3);
    o.match_case = true;
    CHECK(run("Foo foo FOO", "foo", o).size() == 1);
    CHECK(run("Foo foo FOO", "foo", o)[0].start == 4);
    o = Options();
    CHECK(run("abc", "", o).empty());
    CHECK(run("aaaa", "aa", o).size() == 2);          // non-overlapping
    // whole word
    o.whole_word = true;
    CHECK(run("cat concat cat_x cat. (cat)", "cat", o).size() == 3);
    CHECK(run("catcat", "cat", o).empty());
    CHECK(run("cat", "cat", o).size() == 1);
    CHECK(run("x\xC3\xA9 e", "e", o).size() == 1);     // a UTF-8 letter next to it is a word byte
    o = Options();
    // regex
    o.regex = true;
    {
        std::vector<Match> m = run("a1 b22 c333", "[0-9]+", o);
        CHECK(m.size() == 3 && m[1].start == 4 && m[1].end == 6);
    }
    CHECK(run("one\ntwo\nthree", "^t", o).size() == 2);           // ^ is per line
    CHECK(run("one\ntwo\nthree", "e$", o).size() == 2);
    CHECK(run("abc", "x*", o).empty());                            // empty matches are skipped
    bool ok = true; std::string err;
    run("abc", "(", o, &ok, &err);
    CHECK(!ok && !err.empty());
    o.match_case = false;
    CHECK(run("Foo", "foo", o).size() == 1);
    o.whole_word = true;
    CHECK(run("foo foobar", "foo|bar", o).size() == 1);
    o = Options();
    // truncation
    {
        std::vector<Match> v; bool tr = false;
        find_all("aaaaaaaaaa", "a", o, v, nullptr, 4, &tr);
        CHECK(v.size() == 4 && tr);
    }
    // very long line in regex mode is skipped, not a crash
    {
        o.regex = true;
        std::string big(200000, 'a');
        CHECK(run(big, "a+", o).empty());
        CHECK(run(big + "\nbb", "b+", o).size() == 1);
    }
    o = Options();
    // expand + replace_all
    {
        int a, b; std::string r;
        CHECK(replace_all("x foo y foo", "foo", "bar", o, a, b, r) == 2 && a == 2 && b == 11 && r == "bar y bar");
        CHECK(replace_all("nothing", "zzz", "q", o, a, b, r) == 0);
        o.regex = true;
        CHECK(replace_all("john smith", "(\\w+) (\\w+)", "$2, $1", o, a, b, r) == 1 && r == "smith, john");
        CHECK(replace_all("a-b", "-", "$$", o, a, b, r) == 1 && r == "$");
        CHECK(replace_all("a\nb\n", "^", "x", o, a, b, r) == 0);   // empty matches only
        CHECK(replace_all("(", "(", "x", o, a, b, r) == -1);
        o.regex = false;
        CHECK(replace_all("a.b", ".", "$1", o, a, b, r) == 1 && r == "$1");   // literal in plain mode
        std::vector<Match> v = run("one two\nthree two", "two", o);
        CHECK(v.size() == 2);
        o.regex = true;
        CHECK(expand("one two\nthree two", v[1], "t(w)o", "[$1]", o) == "[w]");
        CHECK(expand("one two\nthree two", v[1], "^t", "x", o) == "x");   // not a ^ match here: falls back to the literal
    }
    // regex replace_all runs in one pass: same result as expanding every match on its own
    {
        Options r; r.regex = true;
        int a, b; std::string out;
        const std::string text = "alpha one\nxx Alpha two\n\nalpha alpha\nend";
        CHECK(replace_all(text, "(al)(ph)a", "$2$1", r, a, b, out) == 4 && out == "phal one\nxx phAl two\n\nphal phal");
        CHECK(a == 0 && b == 35);
        std::vector<Match> ms; find_all(text, "(al)(ph)a", r, ms);
        std::string manual; size_t pos = static_cast<size_t>(ms.front().start);
        for (size_t i = 0; i < ms.size(); ++i) {
            manual.append(text, pos, static_cast<size_t>(ms[i].start) - pos);
            manual += expand(text, ms[i], "(al)(ph)a", "$2$1", r);
            pos = static_cast<size_t>(ms[i].end);
        }
        CHECK(manual == out);
        CHECK(replace_all("a1 b22 c333", "\\d+", "<$&>", r, a, b, out) == 3 && out == "<1> b<22> c<333>" && a == 1 && b == 11);
        CHECK(replace_all("x\ny\n", "^y$", "Z", r, a, b, out) == 1 && out == "Z" && a == 2 && b == 3);   // anchors work per line
        CHECK(replace_all("abc", "", "x", r, a, b, out) == 0);                                    // empty query
        CHECK(replace_all("a b", "(", "x", r, a, b, out) == -1);                                   // invalid pattern
        std::string err;
        CHECK(replace_all("a b", "(", "x", r, a, b, out, &err) == -1 && !err.empty());
        const std::string longline(20000, 'a');
        CHECK(replace_all(longline + "\nab", "a", "x", r, a, b, out) == 1 && a == 20001 && out == "x");   // lines over the limit are skipped
    }
    // plain replace_all: an empty query changes nothing
    {
        Options p; int a, b; std::string out;
        CHECK(replace_all("abc", "", "x", p, a, b, out) == 0);
    }
    CHECK(escape_regex("a.b*(c)") == "a\\.b\\*\\(c\\)");

    std::printf("%d/%d find checks passed\n", g_total - g_fail, g_total);
    return g_fail ? 1 : 0;
}
