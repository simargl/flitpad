// Tests RecentFiles (the recently-used.xbel list). Run: make test
#include "../RecentFiles.h"

#include <iostream>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static size_t count(const std::string& s, const std::string& what) {
    size_t n = 0, p = 0;
    while ((p = s.find(what, p)) != std::string::npos) { ++n; p += what.size(); }
    return n;
}

int main() {
    using namespace RecentFiles;
    CHECK(file_uri("/home/u/a b.txt") == "file:///home/u/a%20b.txt");
    CHECK(file_uri("/x/ü&.c") == "file:///x/%C3%BC%26.c");
    CHECK(iso_time(0) == "1970-01-01T00:00:00Z");
    CHECK(mime_for("/a/b.PY") == "text/x-python");
    CHECK(mime_for("/a/Makefile") == "text/plain");
    CHECK(mime_for("/a.d/readme") == "text/plain");

    const std::string a = record("", "/p/a.cpp", "Flitpad", "flitpad %u", 1000);
    CHECK(a.find("<xbel version=\"1.0\"") == 0 || a.find("<xbel version") != std::string::npos);
    CHECK(count(a, "<bookmark href=") == 1);
    CHECK(a.find("href=\"file:///p/a.cpp\"") != std::string::npos);
    CHECK(a.find("type=\"text/x-c++src\"") != std::string::npos);
    CHECK(a.find("name=\"Flitpad\" exec=\"flitpad %u\"") != std::string::npos);
    CHECK(a.find("count=\"1\"") != std::string::npos);
    CHECK(a.find("</xbel>") != std::string::npos);

    const std::string b = record(a, "/p/b.py", "Flitpad", "flitpad %u", 2000);
    CHECK(count(b, "<bookmark href=") == 2);
    CHECK(b.find("a.cpp") < b.find("b.py"));                       // newest last

    const std::string c = record(b, "/p/a.cpp", "Flitpad", "flitpad %u", 3000);   // used again
    CHECK(count(c, "<bookmark href=") == 2);
    CHECK(c.find("b.py") < c.find("a.cpp"));                       // moved to the end
    CHECK(c.find("count=\"2\"") != std::string::npos);
    CHECK(c.find("visited=\"1970-01-01T00:50:00Z\"") != std::string::npos);
    CHECK(c.find("added=\"1970-01-01T00:16:40Z\"") != std::string::npos);   // the first use stays the "added" time

    // another application's entries are kept, and a second application is added to an existing entry
    const std::string other =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\" xmlns:bookmark=\"x\" xmlns:mime=\"y\">\n"
        "  <bookmark href=\"file:///p/z.txt\" added=\"2020-01-01T00:00:00Z\" modified=\"2020-01-01T00:00:00Z\" visited=\"2020-01-01T00:00:00Z\">\n"
        "    <info><metadata owner=\"http://freedesktop.org\"><mime:mime-type type=\"text/plain\"/>\n"
        "      <bookmark:applications>\n        <bookmark:application name=\"gedit\" exec=\"gedit %u\" modified=\"2020-01-01T00:00:00Z\" count=\"4\"/>\n      </bookmark:applications>\n"
        "    </metadata></info>\n  </bookmark>\n</xbel>\n";
    const std::string d = record(other, "/p/z.txt", "Flitpad", "flitpad %u", 5000);
    CHECK(count(d, "<bookmark href=") == 1);
    CHECK(d.find("name=\"gedit\"") != std::string::npos && d.find("count=\"4\"") != std::string::npos);
    CHECK(d.find("name=\"Flitpad\"") != std::string::npos);
    CHECK(d.find("added=\"2020-01-01T00:00:00Z\"") != std::string::npos);
    const std::string e = record(d, "/p/y.txt", "Flitpad", "flitpad %u", 6000);
    CHECK(count(e, "<bookmark href=") == 2 && e.find("gedit") != std::string::npos);

    // the cap drops the oldest
    std::string many;
    for (int i = 0; i < 12; ++i) many = record(many, "/p/f" + std::to_string(i) + ".txt", "Flitpad", "flitpad %u", 100 + i, 5);
    CHECK(count(many, "<bookmark href=") == 5);
    CHECK(many.find("f0.txt") == std::string::npos && many.find("f11.txt") != std::string::npos);

    // something that is not an xbel document is never replaced
    CHECK(record("hello", "/p/a.txt", "Flitpad", "flitpad %u", 1).empty());
    CHECK(record("<xbel version=\"1.0\"><bookmark href=\"x\">", "/p/a.txt", "Flitpad", "flitpad %u", 1).empty());

    // an href with characters XML needs escaped
    const std::string f = record("", "/p/a&b.txt", "Flitpad", "flitpad %u", 1);
    CHECK(f.find("a%26b.txt") != std::string::npos);

    if (failures) { std::cerr << failures << " of " << checks << " checks FAILED\n"; return 1; }
    std::cout << checks << "/" << checks << " recent-files checks passed\n";
    return 0;
}
