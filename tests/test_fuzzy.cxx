// Tests for Fuzzy.cxx: fuzzy scoring and the approximate symbol scanner.
#include "../Fuzzy.h"
#include <cstdio>
#include <string>

static int checks = 0, failures = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static bool has(const std::vector<Fuzzy::Symbol>& v, const char* name, int line, const char* kind = nullptr) {
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].name == name && v[i].line == line && (!kind || v[i].kind == kind)) return true;
    return false;
}

int main() {
    using namespace Fuzzy;

    // ---- score ----
    CHECK(score("", "anything") == 0);
    CHECK(score("abc", "ab") == -1);
    CHECK(score("xyz", "abcdef") == -1);
    CHECK(score("edt", "TextEditorApp.cxx") >= 0);
    CHECK(score("TEA", "src/TextEditorApp.cxx") >= 0);
    CHECK(score("zz", "Zebra") == -1);
    CHECK(score("main", "main.cxx") > score("main", "domain_name_x.cxx"));            // file-name prefix beats scattered hit
    CHECK(score("main.cxx", "main.cxx") > score("main.cxx", "src/old/main.cxx.bak"));
    CHECK(score("tea", "TextEditorApp.cxx") > score("tea", "tests/each_all.txt"));      // camelCase humps
    CHECK(score("app", "TextEditorApp.cxx") > score("app", "a/p/p/x.cxx"));
    CHECK(score("fo", "src/foo.c") > score("fo", "fox/readme"));                         // inside the file name

    std::vector<int> pos;
    CHECK(score("tea", "TextEditorApp", &pos) >= 0 && pos.size() == 3 && pos[0] == 0 && pos[1] == 1 && pos[2] == 10);
    CHECK(score("zzz", "abc", &pos) == -1 && pos.empty());
    CHECK(score("ab", "a_b_ab", &pos) >= 0 && pos.size() == 2 && pos[0] == 4 && pos[1] == 5);   // tightest window
    CHECK(score("é", "café") >= 0);                                                      // UTF-8 bytes compare raw

    // ---- symbols ----
    std::vector<Symbol> s;
    s = find_symbols("Python", "import x\nclass Foo:\n    def bar(self):\n        pass\nasync def baz():\n  x = 1\n");
    CHECK(has(s, "Foo", 1, "class") && has(s, "bar", 2, "fn") && has(s, "baz", 4, "fn") && s.size() == 3);

    s = find_symbols("Ruby", "class Foo < Bar\n  def self.make\n  end\n  def run(x)\nend\nmodule M\nend\n");
    CHECK(has(s, "Foo", 0, "class") && has(s, "self.make", 1, "fn") && has(s, "run", 3, "fn") && has(s, "M", 5, "class") && s.size() == 4);
    s = find_symbols("Lua", "local function a()\nend\nfunction M.b()\nend\nlocal x = 1\nfunction M:c() end\n");
    CHECK(has(s, "a", 0, "fn") && has(s, "M.b", 2, "fn") && has(s, "M:c", 5, "fn") && s.size() == 3);
    s = find_symbols("Kotlin", "package x\nprivate suspend fun <T> go(a: T) {}\ndata class P(val a: Int)\nobject O\ninterface I\n");
    CHECK(has(s, "go", 1, "fn") && has(s, "P", 2, "class") && has(s, "O", 3, "class") && has(s, "I", 4, "type") && s.size() == 4);
    s = find_symbols("Swift", "public final class A {\n  class func make() {}\n  func run() {}\n}\nstruct S {}\nextension A {}\nprotocol Q {}\n");
    CHECK(has(s, "A", 0, "class") && has(s, "make", 1, "fn") && has(s, "run", 2, "fn") && has(s, "S", 4, "class") && has(s, "Q", 6, "type"));
    s = find_symbols("Scala", "object Main {\n  def f(x: Int) = x\n}\ncase class P(a: Int)\ntrait T\n");
    CHECK(has(s, "Main", 0, "class") && has(s, "f", 1, "fn") && has(s, "P", 3, "class") && has(s, "T", 4, "class"));
    s = find_symbols("Perl", "package Foo;\nsub new {\n}\n");
    CHECK(has(s, "Foo;", 0, "class") == false && has(s, "new", 1, "fn") && s.size() == 2);
    s = find_symbols("PowerShell", "Function Get-Thing {\n}\nfilter Pick { }\nclass Foo {}\n");
    CHECK(has(s, "Get-Thing", 0, "fn") && has(s, "Pick", 2, "fn") && has(s, "Foo", 3, "class"));
    s = find_symbols("Haskell", "module Main where\ndata Shape = Circle\nmain :: IO ()\nmain = pure ()\narea s = 1\nclass Eq a where\n  foo :: a\n");
    CHECK(has(s, "Shape", 1, "type") && has(s, "main", 2, "fn") && has(s, "Eq", 5, "class") && s.size() == 3);
    s = find_symbols("R", "f <- function(x) {\n}\ng.h = function() 1\nx <- 3\n");
    CHECK(has(s, "f", 0, "fn") && has(s, "g.h", 2, "fn") && s.size() == 2);
    s = find_symbols("Julia", "module M\nfunction f(x)\nend\nmutable struct P\nend\nabstract type A end\n");
    CHECK(has(s, "M", 0, "class") && has(s, "f", 1, "fn") && has(s, "P", 3, "class") && has(s, "A", 5, "type"));
    s = find_symbols("Objective-C", "@interface Foo : NSObject\n- (void)doIt:(int)x;\n@end\nint main(void) {\n}\n");
    CHECK(has(s, "Foo", 0, "class") && has(s, "doIt", 1, "method") && has(s, "main", 3, "fn"));
    s = find_symbols("Batch", "@echo off\n:start\n:: c\ngoto :start\n");
    CHECK(s.size() == 1 && has(s, "start", 1, "fn"));
    s = find_symbols("Dart", "abstract class A {}\nmixin M {}\nenum E { a }\n");
    CHECK(has(s, "A", 0, "class") && has(s, "M", 1, "type") && has(s, "E", 2, "type"));
    s = find_symbols("Groovy", "class A {\n  def run() {}\n}\n");
    CHECK(has(s, "A", 0, "class") && has(s, "run", 1, "fn"));

    s = find_symbols("Markdown", "# Title\ntext\n## Sub\n```\n# not a heading\n```\n### Last\n#nospace\n");
    CHECK(s.size() == 3 && has(s, "Title", 0, "#") && has(s, "Sub", 2, "##") && has(s, "Last", 6, "###"));

    s = find_symbols("C++",
        "#include <x>\n"
        "class Widget {\n"
        "    void inline_method() {}\n"
        "};\n"
        "struct Fwd;\n"
        "int main(int argc, char** argv) {\n"
        "    foo(1);\n"
        "}\n"
        "void Widget::draw() const\n"
        "{\n"
        "}\n"
        "static int helper(int a);\n"
        "namespace ns {\n"
        "enum class Color { Red };\n");
    CHECK(has(s, "Widget", 1, "class") && has(s, "main", 5, "fn") && has(s, "Widget::draw", 8, "fn"));
    CHECK(has(s, "ns", 12) && has(s, "Color", 13));
    CHECK(!has(s, "Fwd", 4) && !has(s, "helper", 11) && !has(s, "foo", 6) && !has(s, "inline_method", 2));

    s = find_symbols("JavaScript",
        "export default function App() {}\n"
        "const add = (a, b) => a + b;\n"
        "const n = 5;\n"
        "class Store extends Base {\n"
        "  async load(id) {\n"
        "  }\n"
        "  if (x) {\n"
        "}\n");
    CHECK(has(s, "App", 0, "fn") && has(s, "add", 1, "fn") && has(s, "Store", 3, "class") && has(s, "load", 4, "method"));
    CHECK(!has(s, "n", 2) && !has(s, "if", 6));

    s = find_symbols("Rust", "pub struct A;\nimpl Foo for A {\n    pub(crate) async fn run(&self) {}\n}\nfn main() {}\nmod m;\n");
    CHECK(has(s, "A", 0, "class") && has(s, "impl Foo for A", 1) && has(s, "run", 2, "fn") && has(s, "main", 4, "fn") && has(s, "m", 5));

    s = find_symbols("Go", "package x\nfunc (s *S) Do() {}\nfunc Main() {}\ntype T struct {\n}\n");
    CHECK(has(s, "Do", 1, "fn") && has(s, "Main", 2) && has(s, "T", 3, "type"));

    s = find_symbols("Java", "public class A {\n    private static int f(int x) {\n        return x;\n    }\n    int field = 3;\n}\n");
    CHECK(has(s, "A", 0, "class") && has(s, "f", 1, "method") && s.size() == 2);

    s = find_symbols("Makefile", "CC = gcc\nall: main.o\n\t$(CC) x\n.PHONY: all\nclean:\n\trm x\n%.o: %.c\n");
    CHECK(has(s, "all", 1, "target") && has(s, "clean", 4, "target") && s.size() == 2);

    s = find_symbols("Shell Script", "#!/bin/sh\nfoo() {\n}\nfunction bar {\n}\necho hi\n");
    CHECK(has(s, "foo", 1) && has(s, "bar", 3) && s.size() == 2);

    s = find_symbols("SQL", "CREATE TABLE IF NOT EXISTS users (id int);\ncreate or replace view v as select 1;\nselect 1;\n");
    CHECK(has(s, "users", 0) && has(s, "v", 1) && s.size() == 2);

    s = find_symbols("TOML", "[package]\nname = 'x'\n[[bin]]\n");
    CHECK(has(s, "package", 0) && has(s, "bin", 2));

    CHECK(find_symbols("Plain Text", "# not code\n").empty());
    CHECK(find_symbols("Python", "").empty());
    CHECK(find_symbols("C", "int main(void)\r\n{\r\n}\r\n").size() == 1);
    {
        std::string big;
        for (int i = 0; i < 20000; ++i) big += "def f" + std::to_string(i) + "():\n    pass\n";
        CHECK(find_symbols("Python", big, 100).size() == 100);
    }

    {   // which symbol the caret is in
        std::vector<Symbol> sy;
        CHECK(symbol_at_line(sy, 5) == -1);
        Symbol a; a.line = 3; a.name = "a"; a.kind = "fn";
        Symbol b; b.line = 10; b.name = "b"; b.kind = "fn";
        sy.push_back(a); sy.push_back(b);
        CHECK(symbol_at_line(sy, 0) == -1 && symbol_at_line(sy, 2) == -1);
        CHECK(symbol_at_line(sy, 3) == 0 && symbol_at_line(sy, 9) == 0);
        CHECK(symbol_at_line(sy, 10) == 1 && symbol_at_line(sy, 500) == 1);
    }

    // a whole-word match beats a longer word that merely starts the same way
    CHECK(score("ISO-8859-1", "Save as ISO-8859-1 (Western European)") > score("ISO-8859-1", "Save as ISO-8859-14 (Celtic)"));
    CHECK(score("ISO-8859-1", "Save as ISO-8859-1 (Western European)") > score("ISO-8859-1", "Save as ISO-8859-15 (Western European)"));

    std::printf("%d/%d fuzzy checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
