// Tests Recovery: snapshot round trip, atomic replace, corrupt and truncated files. Run: make test
#include "../Recovery.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <unistd.h>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static std::string slurp(const std::string& p) {
    std::ifstream in(p.c_str(), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
static void spit(const std::string& p, const std::string& s) { std::ofstream(p.c_str(), std::ios::binary) << s; }

static Recovery::Snapshot make(const std::string& path, const std::string& text, int order) {
    Recovery::Snapshot s;
    s.path = path; s.text = text; s.order = order;
    return s;
}

int main() {
    char tmpl[] = "/tmp/flitpad_recovery_XXXXXX";
    if (!mkdtemp(tmpl)) return 2;
    const std::string base = tmpl, dir = base + "/rec";   // does not exist yet

    CHECK(Recovery::load_all(dir).empty());   // missing folder is fine
    Recovery::remove_all(dir);                // and so is cleaning it
    Recovery::remove_one(dir, "/x");

    Recovery::Snapshot a = make("/home/u/a.txt", std::string("line1\n\nline3 \xc3\xa9\n\n\n"), 1);
    a.crlf = true; a.mtime = 1700000000; a.cursor = 7;
    CHECK(Recovery::write(dir, a));
    Recovery::Snapshot b = make("/home/u/untitled", "", 0);
    b.untitled = true;
    CHECK(Recovery::write(dir, b));
    Recovery::Snapshot c = make("/home/u/c.txt", "size: 3\n\nFLITPAD-RECOVERY 1\npath: x\n", 2);   // text that looks like a header
    CHECK(Recovery::write(dir, c));

    std::vector<Recovery::Snapshot> all = Recovery::load_all(dir);
    CHECK(all.size() == 3);
    if (all.size() == 3) {
        CHECK(all[0].path == "/home/u/untitled" && all[0].untitled && all[0].text.empty());
        CHECK(all[1].path == a.path && all[1].text == a.text && all[1].crlf && all[1].mtime == 1700000000 && all[1].cursor == 7);
        CHECK(all[2].text == c.text);
    }

    a.text = "new text"; a.cursor = 999;   // cursor beyond the text is clamped on load
    CHECK(Recovery::write(dir, a));
    all = Recovery::load_all(dir);
    CHECK(all.size() == 3);
    bool found = false;
    for (size_t i = 0; i < all.size(); ++i) if (all[i].path == a.path) { found = true; CHECK(all[i].text == "new text" && all[i].cursor == 8); }
    CHECK(found);
    CHECK(access((dir + "/" + Recovery::file_name_for(a.path) + ".tmp").c_str(), F_OK) != 0);

    const std::string good = slurp(dir + "/" + Recovery::file_name_for(a.path));
    spit(dir + "/trunc.rec", good.substr(0, good.size() - 3));
    spit(dir + "/padded.rec", good + "extra");
    spit(dir + "/garbage.rec", "hello world");
    spit(dir + "/empty.rec", "");
    spit(dir + "/nosize.rec", "FLITPAD-RECOVERY 1\npath: /x\n\nabc");
    spit(dir + "/badsize.rec", "FLITPAD-RECOVERY 1\npath: /x\nsize: -1\n\nabc");
    spit(dir + "/hugesize.rec", "FLITPAD-RECOVERY 1\npath: /x\nsize: 99999999999999999999\n\nabc");
    spit(dir + "/nopath.rec", "FLITPAD-RECOVERY 1\nsize: 3\n\nabc");
    spit(dir + "/noend.rec", "FLITPAD-RECOVERY 1\npath: /x\nsize: 3");
    spit(dir + "/other.txt", good);   // not a .rec file
    CHECK(Recovery::load_all(dir).size() == 3);
    for (size_t cut = 0; cut < good.size(); ++cut) {   // every possible truncation is rejected
        spit(dir + "/cut.rec", good.substr(0, cut));
        CHECK(Recovery::load_all(dir).size() == 3);
    }
    std::remove((dir + "/cut.rec").c_str());

    Recovery::remove_one(dir, b.path);
    CHECK(Recovery::load_all(dir).size() == 2);
    spit(dir + "/leftover.rec.tmp", "partial");
    Recovery::remove_all(dir);
    CHECK(Recovery::load_all(dir).empty());
    CHECK(access((dir + "/other.txt").c_str(), F_OK) == 0);   // foreign files are left alone
    CHECK(access((dir + "/leftover.rec.tmp").c_str(), F_OK) != 0);

    CHECK(Recovery::file_name_for("/a") != Recovery::file_name_for("/b"));
    CHECK(Recovery::file_name_for("/a") == Recovery::file_name_for("/a"));

    std::string cmd = "rm -rf '" + base + "'";
    if (std::system(cmd.c_str()) != 0) {}
    std::cout << (checks - failures) << "/" << checks << " checks passed\n";
    return failures ? 1 : 0;
}
