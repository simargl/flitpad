// Tests RunLogic (placeholders, locations, output cleaning) and ProcessRunner. Run: make test
#include "../RunLogic.h"
#include "../ProcessRunner.h"

#include <chrono>
#include <iostream>
#include <thread>
#include <unistd.h>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static bool loc(const std::string& s, std::string& p, int& l, int& c) { return RunLogic::parse_location(s, p, l, c); }

static std::string run_to_end(ProcessRunner& r, int ms = 5000) {
    std::string out;
    for (int i = 0; i < ms / 10; ++i) {
        if (!r.poll(out)) return out;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return out + "<<TIMEOUT>>";
}

int main() {
    using namespace RunLogic;
    // placeholders
    CHECK(expand("python3 %f", "/home/u/a.py") == "python3 /home/u/a.py");
    CHECK(expand("cc %f -o %e && ./%e", "/p/x.c") == "cc /p/x.c -o x && ./x");
    CHECK(expand("echo %n in %d", "/my dir/it's.txt") == "echo 'it'\\''s.txt' in '/my dir'");
    CHECK(expand("100%% %z %", "/a.c") == "100% %z %");
    CHECK(expand("run %f", "C:\\My Files\\a.py", true) == "run \"C:\\My Files\\a.py\"");
    CHECK(expand("%e", "/a/archive.tar.gz") == "archive.tar");
    CHECK(expand("%e", "/a/.bashrc") == ".bashrc");
    CHECK(uses_file("make") == false && uses_file("python %f") && uses_file("echo 100%%") == false && uses_file("ls %d"));
    CHECK(default_command("a.py") == "python3 %f" && default_command("a.py", true) == "python %f");
    {   // build: project files win, else the compiler for the type
        auto none = [](int, const std::string&) { return false; };
        CHECK(default_build("a.c", none).command == "cc -Wall -o %e %f" && default_build("a.c", none).up == 0);
        CHECK(default_build("a.py", none).command == "python3 -m py_compile %f" && default_build("a.py", none, true).command == "python -m py_compile %f");
        CHECK(default_build("notes.txt", none).command.empty());
        auto mk1 = [](int up, const std::string& n) { return up == 1 && n == "Makefile"; };
        BuildPlan p = default_build("src/a.c", mk1);
        CHECK(p.command == "make" && p.up == 1);
        auto far = [](int up, const std::string& n) { return up == 4 && n == "Makefile"; };
        CHECK(default_build("a.c", far).command == "cc -Wall -o %e %f");   // too far away
        auto cargo = [](int up, const std::string& n) { return up == 2 && n == "Cargo.toml"; };
        CHECK(default_build("main.rs", cargo).command == "cargo build" && default_build("main.rs", cargo).up == 2);
        auto both = [](int up, const std::string& n) { return (up == 0 && n == "go.mod") || (up == 1 && n == "Makefile"); };
        CHECK(default_build("x.go", both).command == "go build ./..." && default_build("x.go", both).up == 0);   // nearest wins
    }
    CHECK(default_command("Makefile") == "make" && default_command("notes.txt").empty() && default_command("x.CPP") == "c++ -Wall -o %e %f && ./%e");
    CHECK(extension_key("a.CPP") == "cpp" && extension_key("Makefile").empty() && extension_key("a.") .empty() && extension_key("a.b-c").empty());

    // locations
    std::string p; int l = 0, c = 0;
    CHECK(loc("main.cpp:12:5: error: 'x' was not declared", p, l, c) && p == "main.cpp" && l == 12 && c == 5);
    CHECK(loc("src/a.c:7: warning: unused", p, l, c) && p == "src/a.c" && l == 7 && c == 0);
    CHECK(loc("/abs/path/b.h:3:1: note: here", p, l, c) && p == "/abs/path/b.h" && l == 3 && c == 1);
    CHECK(loc("In file included from a.h:4:", p, l, c) && p == "a.h" && l == 4);
    CHECK(loc("  File \"/x/y.py\", line 15, in <module>", p, l, c) && p == "/x/y.py" && l == 15);
    CHECK(loc("C:\\proj\\a.c:8:2: error: x", p, l, c) && p == "C:\\proj\\a.c" && l == 8 && c == 2);
    CHECK(loc("src\\a.cpp(21,9): error C2065: 'y'", p, l, c) && p == "src\\a.cpp" && l == 21 && c == 9);
    CHECK(loc("a.cs(5): warning", p, l, c) && l == 5 && c == 0);
    CHECK(!loc("hello world", p, l, c) && !loc("", p, l, c) && !loc(":12:3: x", p, l, c));
    CHECK(!loc("http://example.com:8080/x", p, l, c));
    CHECK(!loc("time 12:30:45 done", p, l, c));
    CHECK(!loc("a.c:12abc", p, l, c));
    CHECK(!loc("a.c:0:1: x", p, l, c));
    CHECK(!loc("File \"x.py\", line abc", p, l, c));

    // output cleaning, also across chunk borders
    OutputFilter f;
    CHECK(f.feed("\033[31mred\033[0m plain\n") == "red plain\n");
    CHECK(f.feed("a\r\nb\rc") == "a\nb\nc");
    OutputFilter g;
    std::string s = g.feed("x\033[3");
    s += g.feed("1;1my\033");
    s += g.feed("[0mz\033]0;title\a!");
    CHECK(s == "xyz!");
    OutputFilter h;
    CHECK(h.feed("\033") == "" && h.feed("c|") == "|");   // ESC c (reset) split in two
    OutputFilter z;
    CHECK(z.feed(std::string("a\0b", 3)) == "ab");

    CHECK(classify("main.c:1:1: error: boom") == ERROR_LINE);
    CHECK(classify("Traceback (most recent call last):") == ERROR_LINE);
    CHECK(classify("x.c:1: Warning: meh") == WARNING_LINE);
    CHECK(classify("all good") == NORMAL);

    // processes
    {
        ProcessRunner r; std::string err;
        CHECK(r.start("echo out; echo err 1>&2; exit 3", "/tmp", err));
        const std::string out = run_to_end(r);
        CHECK(out.find("out\n") != std::string::npos && out.find("err\n") != std::string::npos);
        CHECK(r.finished() && r.exit_code() == 3 && !r.was_stopped());
    }
    {
        ProcessRunner r; std::string err;   // working folder
        CHECK(r.start("pwd", "/usr", err));
        CHECK(run_to_end(r) == "/usr\n" && r.exit_code() == 0);
    }
    {
        ProcessRunner r; std::string err;   // bad folder, bad command
        CHECK(!r.start("true", "/no/such/folder", err) && !err.empty());
        CHECK(r.start("definitely-not-a-command-xyz", "/tmp", err));
        const std::string out = run_to_end(r);
        CHECK(r.exit_code() == 127 && !out.empty());
    }
    {
        ProcessRunner r; std::string err;   // stop() ends the whole tree, including children
        CHECK(r.start("sleep 30 & sleep 30; echo never", "/tmp", err));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        CHECK(r.running());
        const auto t0 = std::chrono::steady_clock::now();
        r.stop();
        const long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        CHECK(ms < 1000 && !r.running() && r.was_stopped());
        std::string out;
        CHECK(!r.poll(out) && out.empty());
    }
    {
        ProcessRunner r; std::string err;   // a background child that keeps the pipe open does not hang us
        CHECK(r.start("(sleep 3 &) ; echo started", "/tmp", err));
        const auto t0 = std::chrono::steady_clock::now();
        const std::string out = run_to_end(r);
        const long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        CHECK(out == "started\n" && ms < 1500);
    }
    {
        ProcessRunner r; std::string err;   // lots of output, no stdin
        CHECK(r.start("seq 1 200000; cat", "/tmp", err));
        const std::string out = run_to_end(r, 20000);
        CHECK(out.size() > 1000000 && out.find("<<TIMEOUT>>") == std::string::npos && r.exit_code() == 0);
    }
    {
        ProcessRunner r; std::string err;   // restart: the destructor / start() end a running command
        CHECK(r.start("sleep 30", "/tmp", err));
        CHECK(r.start("echo second", "/tmp", err));
        CHECK(run_to_end(r) == "second\n");
    }

    std::cout << (checks - failures) << "/" << checks << " run checks passed\n";
    return failures ? 1 : 0;
}
