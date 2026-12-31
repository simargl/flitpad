// Tests the editing helpers added for auto-pairing and text transforms. Run: make test
#include "../EditHelpers.h"

#include <iostream>

using namespace EditHelpers;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static std::string apply(const std::string& d, const RegionEdit& r) { return d.substr(0, r.start) + r.text + d.substr(r.end); }

int main() {
    // ---- auto pair ----
    CHECK(auto_pair("C++", 0, 0, '(', false) == PAIR_INSERT);
    CHECK(auto_pair("C++", 'f', 0, '(', false) == PAIR_INSERT);          // foo( at the end
    CHECK(auto_pair("C++", ' ', 'x', '(', false) == PAIR_NONE);          // before a word: leave it
    CHECK(auto_pair("C++", 0, ')', '(', false) == PAIR_INSERT);
    CHECK(auto_pair("C++", 0, ')', ')', false) == PAIR_OVERTYPE);
    CHECK(auto_pair("C++", 0, 'x', ')', false) == PAIR_NONE);
    CHECK(auto_pair("C++", 0, 0, '{', true) == PAIR_WRAP);
    CHECK(auto_pair("C++", 0, 0, '"', false) == PAIR_INSERT);
    CHECK(auto_pair("C++", 0, '"', '"', false) == PAIR_OVERTYPE);
    CHECK(auto_pair("C++", 'a', 0, '"', false) == PAIR_NONE);            // closing quote typed after a word
    CHECK(auto_pair("C++", '"', 0, '"', false) == PAIR_NONE);            // third quote of """
    CHECK(auto_pair("Python", ' ', 0, '\'', false) == PAIR_INSERT);
    CHECK(auto_pair("Plain Text", ' ', 0, '\'', false) == PAIR_NONE);    // apostrophe
    CHECK(auto_pair("Markdown", 't', 0, '\'', false) == PAIR_NONE);
    CHECK(auto_pair("Rust", ' ', 'a', '\'', false) == PAIR_NONE);        // 'a lifetime
    CHECK(auto_pair("C++", 0, 0, '`', false) == PAIR_NONE);
    CHECK(auto_pair("JavaScript", 0, 0, '`', false) == PAIR_INSERT);
    CHECK(auto_pair("C++", 0, 0, 'x', false) == PAIR_NONE);
    CHECK(closer_of('(') == ')' && closer_of('[') == ']' && closer_of('{') == '}' && closer_of('"') == '"');
    CHECK(is_empty_pair('(', ')') && is_empty_pair('"', '"') && !is_empty_pair('(', ']') && !is_empty_pair('a', ')'));

    // ---- diff_edit ----
    {
        RegionEdit r = diff_edit("abc def", "abc  def", 5);
        CHECK(r.valid && apply("abc def", r) == "abc  def" && r.text == " ");
        CHECK(r.cursor == 6);
        CHECK(!diff_edit("same", "same", 0).valid);
        r = diff_edit("a\nb\n", "a\nc\n", 0);
        CHECK(r.start == 2 && r.end == 3 && r.text == "c" && r.cursor == 0);
    }

    // ---- whitespace ----
    CHECK(trim_trailing_whitespace("a  \nb\t\n\n c \r\nd") == "a\nb\n\n c\r\nd");
    CHECK(trim_trailing_whitespace("") == "");
    CHECK(indentation_to_spaces("\tx\n\t\ty\n  \tz\nq\tq", 4) == "    x\n        y\n    z\nq\tq");
    CHECK(indentation_to_tabs("    x\n        y\n      z\n  w\nq    q", 4) == "\tx\n\t\ty\n\t  z\n  w\nq    q");

    // ---- sort / unique / case ----
    CHECK(sort_lines("b\nA\nc\n", false) == "A\nb\nc\n");
    CHECK(sort_lines("b\nA\nc", true) == "c\nb\nA");
    CHECK(sort_lines("b\nB\na", false) == "a\nB\nb");
    CHECK(unique_lines("a\nb\na\nc\nb\n") == "a\nb\nc\n");
    CHECK(change_case("Hello wORLD_x it's", CASE_UPPER) == "HELLO WORLD_X IT'S");
    CHECK(change_case("Hello wORLD", CASE_LOWER) == "hello world");
    CHECK(change_case("hello wORLD it's x-y", CASE_TITLE) == "Hello World It's X-Y");
    CHECK(change_case("\xc3\xa9x", CASE_UPPER) == "\xc3\xa9X");

    // ---- join lines ----
    {
        std::string d = "a(\n    b,\n    c\n);\n";
        RegionEdit r = join_selected_lines(d, 0, 0, 0, false);
        CHECK(r.valid && apply(d, r) == "a( b,\n    c\n);\n");
        r = join_selected_lines(d, 0, 16, 16, true);   // three lines selected
        CHECK(apply(d, r) == "a( b, c\n);\n");
        r = join_selected_lines("only", 0, 0, 0, false);
        CHECK(!r.valid);
        r = join_selected_lines("x  \n\n  y\n", 0, 0, 0, false);
        CHECK(apply("x  \n\n  y\n", r) == "x\n  y\n");
        r = join_selected_lines("a\nb\n", 0, 2, 2, true);   // "a\n" selected: join a and b
        CHECK(apply("a\nb\n", r) == "a b\n");
    }

    // ---- open line ----
    {
        std::string d = "  foo {\nbar\n";
        RegionEdit r = open_line("C++", d, 3, true, 4);
        CHECK(apply(d, r) == "  foo {\n      \nbar\n" && r.cursor == 7 + 1 + 6);
        r = open_line("C++", d, 3, false, 4);
        CHECK(apply(d, r) == "  \n  foo {\nbar\n" && r.cursor == 2);
        r = open_line("C++", "x", 1, true, 4);
        CHECK(apply("x", r) == "x\n" && r.cursor == 2);
        r = open_line("Markdown", "- item", 3, true, 4);
        CHECK(apply("- item", r) == "- item\n- ");
    }

    // ---- word motion ----
    CHECK(word_left("foo bar", 7) == 4);
    CHECK(word_left("foo bar", 4) == 0);
    CHECK(word_left("foo.bar", 4) == 3);
    CHECK(word_left("foo\nbar", 4) == 3);
    CHECK(word_left("foo", 0) == 0);
    CHECK(word_right("foo bar", 0) == 4);
    CHECK(word_right("foo bar", 4) == 7);
    CHECK(word_right("foo.bar", 3) == 4);
    CHECK(word_right("a\nb", 1) == 2);
    CHECK(word_right("x", 1) == 1);

    std::cout << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
