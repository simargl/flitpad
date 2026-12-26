#include "../ProjectIndex.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

static int g_total = 0, g_fail = 0;
#define CHECK(c) do { ++g_total; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void put(const std::string& path, const std::string& text) {
    std::ofstream f(path.c_str(), std::ios::binary);
    f << text;
}

int main() {
    char tmpl[] = "/tmp/flitpad_pi_XXXXXX";
    const char* made = mkdtemp(tmpl);
    if (!made) { std::printf("mkdtemp failed\n"); return 1; }
    const std::string root = made;
    mkdir((root + "/sub").c_str(), 0755);
    mkdir((root + "/.git").c_str(), 0755);
    put(root + "/a.txt", "Hello World\nsecond line\nWORLD again, world twice: world\n");
    put(root + "/sub/b.txt", "xx\r\n  indented WoRlD  \r\nlast world");          // CRLF, match on the last line without newline
    put(root + "/c.txt", "world");                                                  // match at the very start and end
    put(root + "/bin.dat", std::string("abc\0world", 9));                           // binary: skipped
    put(root + "/.git/config", "world");                                            // hidden folder: not indexed
    put(root + "/empty.txt", "");

    const std::vector<std::string> files = ProjectIndex::list_files(root);
    CHECK(files.size() == 5);                                                        // a, bin.dat, c, empty, sub/b
    bool saw_git = false;
    for (size_t i = 0; i < files.size(); ++i) if (files[i].find(".git") != std::string::npos) saw_git = true;
    CHECK(!saw_git);

    ProjectIndex::SearchResult r = ProjectIndex::search(root, files, "world", false);
    CHECK(!r.truncated);
    CHECK(r.hits.size() == 5);                       // a.txt: lines 1 and 3 (one hit per line), b: 2 and 3, c: 1
    int a_lines = 0, b_lines = 0, c_lines = 0;
    std::string b2;
    for (size_t i = 0; i < r.hits.size(); ++i) {
        if (r.hits[i].path == "a.txt") a_lines += r.hits[i].line;
        if (r.hits[i].path == "sub/b.txt") { b_lines += r.hits[i].line; if (r.hits[i].line == 2) b2 = r.hits[i].text; }
        if (r.hits[i].path == "c.txt") c_lines += r.hits[i].line;
        CHECK(r.hits[i].path != "bin.dat");
    }
    CHECK(a_lines == 1 + 3);
    CHECK(b_lines == 2 + 3);
    CHECK(c_lines == 1);
    CHECK(b2 == "indented WoRlD");                   // trimmed, CR removed

    r = ProjectIndex::search(root, files, "world", true);                           // match case
    CHECK(r.hits.size() == 3);                       // a.txt line 3, sub/b.txt line 3, c.txt line 1
    r = ProjectIndex::search(root, files, "WORLD", true);
    CHECK(r.hits.size() == 1 && r.hits[0].path == "a.txt" && r.hits[0].line == 3);
    r = ProjectIndex::search(root, files, "WoRlD", false);                          // mixed-case query
    CHECK(r.hits.size() == 5);
    r = ProjectIndex::search(root, files, "second line", false);
    CHECK(r.hits.size() == 1 && r.hits[0].line == 2);
    r = ProjectIndex::search(root, files, "nothing like this", false);
    CHECK(r.hits.empty());
    r = ProjectIndex::search(root, files, "", false);
    CHECK(r.hits.empty());
    r = ProjectIndex::search(root, files, "world", false, 2);                       // hit limit
    CHECK(r.hits.size() == 2 && r.truncated);
    r = ProjectIndex::search(root, files, "d", false);                              // needle of one character, many candidates
    CHECK(r.hits.size() >= 5);
    r = ProjectIndex::search(root, files, "twice: world world world", false);       // longer than any line
    CHECK(r.hits.empty());

    std::string cmd = "rm -rf '" + root + "'";
    if (std::system(cmd.c_str()) != 0) std::printf("cleanup failed\n");
    std::printf("%d/%d project index checks passed\n", g_total - g_fail, g_total);
    return g_fail ? 1 : 0;
}
