#include "../ChooserLogic.h"
#include <cstdio>

using namespace ChooserLogic;

static int g_total = 0, g_fail = 0;
#define CHECK(c) do { ++g_total; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Entry E(const char* n, bool d, long long s = 0, long long t = 0) { Entry e; e.name = n; e.is_dir = d; e.size = s; e.mtime = t; return e; }

int main() {
    CHECK(format_size(0) == "0 B");
    CHECK(format_size(1023) == "1023 B");
    CHECK(format_size(1536) == "1.5 KB");
    CHECK(format_size(5LL * 1024 * 1024) == "5.0 MB");
    CHECK(format_time(0).empty());
    CHECK(format_time(1700000000).size() == 16);

    CHECK(is_binary_name("a.PNG") && is_binary_name("x.tar.gz") && is_binary_name("m.o"));
    CHECK(!is_binary_name("main.cpp") && !is_binary_name("Makefile") && !is_binary_name("notes.") && !is_binary_name(".gitignore"));

    CHECK(normalize("/a/b/../c/./d") == "/a/c/d");
    CHECK(normalize("/a//b/") == "/a/b/");
    CHECK(normalize("/..") == "/");
    CHECK(normalize("/") == "/");
    CHECK(normalize("a/../..") == "..");
    CHECK(normalize("C:\\x\\y\\..\\z") == "C:/x/z");
    CHECK(normalize("") == ".");
    CHECK(parent_dir("/a/b/") == "/a/");
    CHECK(parent_dir("/a") == "/");
    CHECK(parent_dir("/") == "/");

    CHECK(resolve("/home/u/", "x.txt", "/home/u") == "/home/u/x.txt");
    CHECK(resolve("/home/u/", "../v/y", "/home/u") == "/home/v/y");
    CHECK(resolve("/home/u/", "~/doc/", "/home/u") == "/home/u/doc/");
    CHECK(resolve("/home/u/", "~", "/home/u") == "/home/u");
    CHECK(resolve("/home/u/", "/etc/hosts", "/home/u") == "/etc/hosts");
    CHECK(resolve("/", "..", "/h") == "/");
    CHECK(looks_like_path("a/b") && looks_like_path("~") && looks_like_path("C:x") && !looks_like_path("file.txt") && !looks_like_path(""));

    CHECK(matches_filter("MainWindow.cpp", "main") && matches_filter("a", "") && !matches_filter("abc", "abd"));

    std::vector<Entry> v;
    v.push_back(E("..", true));
    v.push_back(E("b.txt", false, 5, 30));
    v.push_back(E("Zdir", true));
    v.push_back(E("a.txt", false, 50, 10));
    v.push_back(E("adir", true));
    v.push_back(E("C.txt", false, 1, 20));
    sort_entries(v, BY_NAME, true);
    CHECK(v[0].name == ".." && v[1].name == "adir" && v[2].name == "Zdir" && v[3].name == "a.txt" && v[4].name == "b.txt" && v[5].name == "C.txt");
    sort_entries(v, BY_NAME, false);
    CHECK(v[0].name == ".." && v[1].name == "Zdir" && v[2].name == "adir" && v[3].name == "C.txt" && v[5].name == "a.txt");
    sort_entries(v, BY_SIZE, true);
    CHECK(v[3].name == "C.txt" && v[4].name == "b.txt" && v[5].name == "a.txt");
    sort_entries(v, BY_SIZE, false);
    CHECK(v[3].name == "a.txt" && v[5].name == "C.txt" && v[1].is_dir && v[2].is_dir);
    sort_entries(v, BY_DATE, false);
    CHECK(v[3].name == "b.txt" && v[4].name == "C.txt" && v[5].name == "a.txt");

    std::printf("%d/%d chooser checks passed\n", g_total - g_fail, g_total);
    return g_fail ? 1 : 0;
}
