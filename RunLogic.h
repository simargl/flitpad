#ifndef RUN_LOGIC_H
#define RUN_LOGIC_H

// Pure helpers for "Run": command placeholders, default commands, cleaning program
// output and finding "file:line:col" locations in it. No FLTK.

#include <functional>
#include <string>

namespace RunLogic {

// Placeholders in a command line (values are quoted for the shell when needed):
//   %f full path of the file   %n file name   %e file name without extension
//   %d folder of the file      %%  a percent sign
std::string expand(const std::string& command, const std::string& file_path, bool windows = false);

// True if `command` uses %f, %n, %e or %d (so the file must be saved before running).
bool uses_file(const std::string& command);

// A command for running a file of this name, or "" if there is none.
std::string default_command(const std::string& file_name, bool windows = false);

// How "Build" (F9) works out of the box for a file. A project file in the file's folder or up to
// three folders above wins (Makefile -> make, CMakeLists.txt, Cargo.toml, go.mod); otherwise the
// compiler or syntax checker for the file's type. `up` is how many folders above the file's
// folder the command runs in. command is "" if there is nothing sensible.
// `exists(up, name)` tells whether `name` exists `up` folders above the file's folder.
struct BuildPlan {
    std::string command;
    int up;
    BuildPlan() : up(0) {}
};
BuildPlan default_build(const std::string& file_name, const std::function<bool(int, const std::string&)>& exists,
                        bool windows = false);

// The extension used as the key for remembering commands: lower case letters and digits, "" if none.
std::string extension_key(const std::string& file_name);

// A compiler or interpreter message: "path:12:5: error ...", "path:12: ...", "path(12,5): ...",
// Python's `File "path", line 12`. False if the line has no location.
bool parse_location(const std::string& line, std::string& path, int& line_no, int& col);

// Cleans program output as it arrives in pieces: removes colour/cursor escape sequences (also
// when they are split between two chunks) and carriage returns.
class OutputFilter {
public:
    std::string feed(const std::string& chunk);
private:
    std::string pending_;   // an unfinished escape sequence at the end of the last chunk
};

// How a line of output is shown.
enum LineKind { NORMAL, ERROR_LINE, WARNING_LINE, LOCATION };
LineKind classify(const std::string& line);

}  // namespace RunLogic

#endif
