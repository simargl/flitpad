// Tests Completion (the words offered by auto-complete). Run: make test
#include "../Completion.h"

#include <algorithm>
#include <iostream>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

using namespace Completion;

int main() {
    std::vector<std::string> none;
    std::vector<std::string> texts;
    texts.push_back("int counter = 0; counter++; count_total(counter); int cou");    // being typed: "cou" at 51
    texts.push_back("void count_total(int x) {} COUNTRY country");

    std::vector<std::string> r = candidates(texts, 0, 51, "cou", none);
    CHECK(!r.empty());
    CHECK(r[0] == "counter");                                      // exact case, most frequent (3x)
    CHECK(std::find(r.begin(), r.end(), "count_total") != r.end());
    CHECK(std::find(r.begin(), r.end(), "country") != r.end() && std::find(r.begin(), r.end(), "COUNTRY") != r.end());
    CHECK(r.back() == "COUNTRY" || r[r.size() - 2] == "COUNTRY");   // other-case matches come after exact ones
    CHECK(std::find(r.begin(), r.end(), "cou") == r.end());        // the word being typed is not offered

    std::vector<std::string> decl;
    decl.push_back("count_total");
    r = candidates(texts, 0, 51, "cou", decl);
    CHECK(r[0] == "count_total");                                  // declared names come first (exact case)

    CHECK(candidates(texts, 0, 51, "", none).empty());
    CHECK(candidates(texts, 0, 51, "zzz", none).empty());
    CHECK(candidates(texts, 0, 51, "counter", none).empty());      // nothing longer than what is typed

    std::vector<std::string> n = narrow(r, "coun");
    CHECK(!n.empty() && n[0] == "count_total");
    n = narrow(r, "count_");
    CHECK(n.size() == 1 && n[0] == "count_total");
    n = narrow(r, "COUN");                                         // exact-case first
    CHECK(n.size() >= 2 && n[0] == "COUNTRY");
    CHECK(narrow(r, "counter").empty());

    CHECK(candidates(texts, 0, 51, "cou", none, 2).size() == 2);   // the limit
    CHECK(is_word_byte('a') && is_word_byte('_') && is_word_byte('7') && is_word_byte(0xC3) && !is_word_byte(' ') && !is_word_byte('('));

    // non-ASCII words
    std::vector<std::string> u(1, "árvíztűrő árvíz árnyék ár");
    r = candidates(u, 0, 100, "árv", none);
    CHECK(r.size() == 2);

    if (failures) { std::cerr << failures << " of " << checks << " checks FAILED\n"; return 1; }
    std::cout << checks << "/" << checks << " completion checks passed\n";
    return 0;
}
