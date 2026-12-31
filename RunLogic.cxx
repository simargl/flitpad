#include "RunLogic.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace RunLogic {

static std::string quote(const std::string& s, bool windows) {
    bool plain = !s.empty();
    for (size_t i = 0; i < s.size() && plain; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (!(std::isalnum(c) || c == '/' || c == '.' || c == '_' || c == '-' || c == '+' || c == ',' || c == ':' || c == '@' ||
              c == '=' || c >= 0x80 || (windows && c == '\\')))
            plain = false;
    }
    if (plain) return s;
    std::string out;
    if (windows) {
        out = "\"";
        for (size_t i = 0; i < s.size(); ++i) { if (s[i] == '"') out += '\\'; out += s[i]; }
        return out + "\"";
    }
    out = "'";
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\'') out += "'\\''";
        else out += s[i];
    }
    return out + "'";
}

static void split_path(const std::string& path, std::string& dir, std::string& name) {
    const size_t slash = path.find_last_of("/\\");
    if (slash == std::string::npos) { dir = "."; name = path; }
    else { dir = slash == 0 ? path.substr(0, 1) : path.substr(0, slash); name = path.substr(slash + 1); }
}

std::string expand(const std::string& command, const std::string& file_path, bool windows) {
    std::string dir, name;
    split_path(file_path, dir, name);
    const size_t dot = name.find_last_of('.');
    const std::string stem = (dot == std::string::npos || dot == 0) ? name : name.substr(0, dot);
    std::string out;
    for (size_t i = 0; i < command.size(); ++i) {
        if (command[i] != '%' || i + 1 >= command.size()) { out += command[i]; continue; }
        const char c = command[++i];
        switch (c) {
            case 'f': out += quote(file_path, windows); break;
            case 'n': out += quote(name, windows); break;
            case 'e': out += quote(stem, windows); break;
            case 'd': out += quote(dir, windows); break;
            case '%': out += '%'; break;
            default: out += '%'; out += c; break;
        }
    }
    return out;
}

bool uses_file(const std::string& command) {
    for (size_t i = 0; i + 1 < command.size(); ++i) {
        if (command[i] != '%') continue;
        const char c = command[i + 1];
        if (c == 'f' || c == 'n' || c == 'e' || c == 'd') return true;
        if (c == '%') ++i;
    }
    return false;
}

std::string extension_key(const std::string& file_name) {
    const size_t dot = file_name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 >= file_name.size()) return "";
    std::string ext;
    for (size_t i = dot + 1; i < file_name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(file_name[i]);
        if (!std::isalnum(c)) return "";
        ext += static_cast<char>(std::tolower(c));
    }
    return ext.size() > 12 ? "" : ext;
}

std::string default_command(const std::string& file_name, bool windows) {
    const std::string ext = extension_key(file_name);
    const std::string run = windows ? ".\\%e" : "./%e";
    if (file_name == "Makefile" || file_name == "makefile" || file_name == "GNUmakefile") return "make";
    if (ext == "py") return windows ? "python %f" : "python3 %f";
    if (ext == "js" || ext == "mjs") return "node %f";
    if (ext == "sh" || ext == "bash") return "bash %f";
    if (ext == "rb") return "ruby %f";
    if (ext == "pl") return "perl %f";
    if (ext == "lua") return "lua %f";
    if (ext == "php") return "php %f";
    if (ext == "go") return "go run %f";
    if (ext == "java") return "java %f";
    if (ext == "c") return "cc -Wall -o %e %f && " + run;
    if (ext == "cpp" || ext == "cc" || ext == "cxx") return "c++ -Wall -o %e %f && " + run;
    if (ext == "bat" || ext == "cmd") return "%f";
    return "";
}

BuildPlan default_build(const std::string& file_name, const std::function<bool(int, const std::string&)>& exists, bool windows) {
    BuildPlan p;
    static const struct { const char* file; const char* cmd; } markers[] = {
        {"Makefile", "make"}, {"makefile", "make"}, {"GNUmakefile", "make"},
        {"CMakeLists.txt", "cmake -S . -B build && cmake --build build"},
        {"Cargo.toml", "cargo build"}, {"go.mod", "go build ./..."},
    };
    for (int up = 0; up <= 3; ++up) {
        for (size_t i = 0; i < sizeof(markers) / sizeof(markers[0]); ++i) {
            if (exists && exists(up, markers[i].file)) {
                p.command = markers[i].cmd;
                p.up = up;
                return p;
            }
        }
    }
    const std::string ext = extension_key(file_name);
    const char* py = windows ? "python" : "python3";
    std::string c;
    if (ext == "c") c = "cc -Wall -o %e %f";
    else if (ext == "cpp" || ext == "cc" || ext == "cxx") c = "c++ -Wall -o %e %f";
    else if (ext == "go") c = "go build %f";
    else if (ext == "rs") c = "rustc %f";
    else if (ext == "java") c = "javac %f";
    else if (ext == "py") c = std::string(py) + " -m py_compile %f";
    else if (ext == "sh" || ext == "bash") c = "bash -n %f";
    else if (ext == "js" || ext == "mjs") c = "node --check %f";
    else if (ext == "ts") c = "tsc %f";
    else if (ext == "php") c = "php -l %f";
    else if (ext == "rb") c = "ruby -c %f";
    else if (ext == "pl") c = "perl -c %f";
    p.command = c;
    return p;
}

static bool all_digits(const std::string& s) {
    return !s.empty() && s.size() < 9 && s.find_first_not_of("0123456789") == std::string::npos;
}

static bool plausible_path(const std::string& p) {
    if (p.empty() || p.size() > 1000) return false;
    if (p.find("://") != std::string::npos) return false;
    if (p.find_first_of(" \t") != std::string::npos && p.find_first_of("/\\") == std::string::npos) return false;
    return p.find('.') != std::string::npos || p.find_first_of("/\\") != std::string::npos;
}

bool parse_location(const std::string& raw, std::string& path, int& line_no, int& col) {
    std::string s = raw;
    while (!s.empty() && (s[0] == ' ' || s[0] == '\t')) s.erase(0, 1);
    static const char* const prefixes[] = {"In file included from ", "from "};
    for (size_t i = 0; i < 2; ++i) {
        const std::string p = prefixes[i];
        if (s.compare(0, p.size(), p) == 0) { s.erase(0, p.size()); break; }
    }
    col = 0;

    // Python: File "path", line 12
    if (s.compare(0, 6, "File \"") == 0) {
        const size_t q = s.find('"', 6);
        if (q == std::string::npos || s.compare(q, 8, "\", line ") != 0) return false;
        size_t e = q + 8, n = e;
        while (n < s.size() && std::isdigit(static_cast<unsigned char>(s[n]))) ++n;
        if (!all_digits(s.substr(e, n - e))) return false;
        path = s.substr(6, q - 6);
        line_no = std::atoi(s.substr(e, n - e).c_str());
        return plausible_path(path) && line_no > 0;
    }

    // MSVC: path(12,5): or path(12):
    const size_t paren = s.find('(');
    if (paren != std::string::npos && paren > 0) {
        const size_t close = s.find(')', paren);
        if (close != std::string::npos && close + 1 < s.size() && s[close + 1] == ':') {
            const std::string inner = s.substr(paren + 1, close - paren - 1);
            const size_t comma = inner.find(',');
            const std::string l = inner.substr(0, comma);
            const std::string c = comma == std::string::npos ? "" : inner.substr(comma + 1);
            if (all_digits(l) && (c.empty() || all_digits(c)) && plausible_path(s.substr(0, paren))) {
                path = s.substr(0, paren);
                line_no = std::atoi(l.c_str());
                col = c.empty() ? 0 : std::atoi(c.c_str());
                return line_no > 0;
            }
        }
    }

    // GCC style: path:12:5: or path:12: (a Windows drive letter "C:" is part of the path)
    size_t from = (s.size() > 2 && std::isalpha(static_cast<unsigned char>(s[0])) && s[1] == ':' && (s[2] == '/' || s[2] == '\\')) ? 2 : 0;
    const size_t c1 = s.find(':', from);
    if (c1 == std::string::npos) return false;
    size_t n = c1 + 1, e = n;
    while (e < s.size() && std::isdigit(static_cast<unsigned char>(s[e]))) ++e;
    if (!all_digits(s.substr(n, e - n))) return false;
    line_no = std::atoi(s.substr(n, e - n).c_str());
    if (e < s.size() && s[e] == ':') {   // optional column
        size_t m = e + 1, f = m;
        while (f < s.size() && std::isdigit(static_cast<unsigned char>(s[f]))) ++f;
        if (f > m && all_digits(s.substr(m, f - m))) { col = std::atoi(s.substr(m, f - m).c_str()); e = f; }
    }
    if (e < s.size() && s[e] != ':' && s[e] != ' ') return false;   // "a.c:12abc" is not a location
    path = s.substr(0, c1);
    return line_no > 0 && plausible_path(path);
}

std::string OutputFilter::feed(const std::string& chunk) {
    const std::string in = pending_ + chunk;
    pending_.clear();
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (c == '\033') {
            if (i + 1 >= in.size()) { pending_ = in.substr(i); break; }
            const char k = in[i + 1];
            if (k == '[') {   // CSI: parameters, then a final byte 0x40..0x7e
                size_t j = i + 2;
                while (j < in.size() && static_cast<unsigned char>(in[j]) >= 0x20 && static_cast<unsigned char>(in[j]) <= 0x3f) ++j;
                if (j >= in.size()) { pending_ = in.substr(i); if (pending_.size() > 64) pending_.clear(); break; }
                i = j;   // skip through the final byte
            } else if (k == ']') {   // OSC: up to BEL or ESC backslash
                size_t j = i + 2;
                while (j < in.size() && in[j] != '\a' && !(in[j] == '\033' && j + 1 < in.size() && in[j + 1] == '\\')) ++j;
                if (j >= in.size()) { pending_ = in.substr(i); if (pending_.size() > 1024) pending_.clear(); break; }
                i = (in[j] == '\a') ? j : j + 1;
            } else {
                ++i;   // two-character sequence
            }
            continue;
        }
        if (c == '\r') {
            if (i + 1 < in.size() && in[i + 1] == '\n') continue;   // CRLF
            if (i + 1 >= in.size()) { out += '\n'; continue; }
            out += '\n';   // a lone CR (progress bars) starts a new line instead of overwriting
            continue;
        }
        if (c == '\0') continue;
        out += c;
    }
    return out;
}

static bool contains_word(const std::string& line, const char* word) {
    std::string lower = line;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find(word) != std::string::npos;
}

LineKind classify(const std::string& line) {
    if (contains_word(line, "error") || contains_word(line, "fatal") || contains_word(line, "traceback") ||
        contains_word(line, "exception") || contains_word(line, "undefined reference") || contains_word(line, "failed"))
        return ERROR_LINE;
    if (contains_word(line, "warning")) return WARNING_LINE;
    return NORMAL;
}

}  // namespace RunLogic
