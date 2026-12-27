#include "RecentFiles.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace RecentFiles {

std::string file_uri(const std::string& p) {
    static const char* hex = "0123456789ABCDEF";
    std::string out = "file://";
    for (size_t i = 0; i < p.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(p[i]);
        const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                          c == '/' || c == '-' || c == '_' || c == '.' || c == '~';
        if (safe) out += static_cast<char>(c);
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}

std::string iso_time(std::time_t t) {
    std::tm tmv;
#ifdef _WIN32
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return buf;
}

std::string mime_for(const std::string& path) {
    static const struct { const char* ext; const char* mime; } table[] = {
        {"c", "text/x-csrc"}, {"h", "text/x-chdr"}, {"cpp", "text/x-c++src"}, {"cxx", "text/x-c++src"},
        {"cc", "text/x-c++src"}, {"hpp", "text/x-c++hdr"}, {"hh", "text/x-c++hdr"}, {"hxx", "text/x-c++hdr"},
        {"py", "text/x-python"}, {"md", "text/markdown"}, {"markdown", "text/markdown"},
        {"js", "text/javascript"}, {"json", "application/json"}, {"html", "text/html"}, {"htm", "text/html"},
        {"css", "text/css"}, {"sh", "application/x-shellscript"}, {"rs", "text/rust"}, {"go", "text/x-go"},
        {"java", "text/x-java"}, {"xml", "application/xml"}, {"yml", "application/yaml"}, {"yaml", "application/yaml"},
        {"toml", "application/toml"}, {"lua", "text/x-lua"}, {"rb", "application/x-ruby"}, {"php", "application/x-php"},
        {"csv", "text/csv"}, {"tex", "text/x-tex"}, {"sql", "application/sql"},
    };
    const size_t dot = path.find_last_of("./\\");
    if (dot == std::string::npos || path[dot] != '.') return "text/plain";
    std::string ext = path.substr(dot + 1);
    for (size_t i = 0; i < ext.size(); ++i) if (ext[i] >= 'A' && ext[i] <= 'Z') ext[i] = static_cast<char>(ext[i] - 'A' + 'a');
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); ++i) if (ext == table[i].ext) return table[i].mime;
    return "text/plain";
}

static std::string xml_attr_escape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        switch (s[i]) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            case '\'': o += "&apos;"; break;
            default: o += s[i];
        }
    }
    return o;
}

static const char* HEADER =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<xbel version=\"1.0\"\n"
    "      xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\"\n"
    "      xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\"\n"
    ">\n";

// the value of attribute `name` inside the opening tag that starts at `tag_start`
static std::string attr_of(const std::string& block, const std::string& name) {
    const size_t end = block.find('>');
    const size_t k = block.find(" " + name + "=\"");
    if (k == std::string::npos || (end != std::string::npos && k > end)) return "";
    const size_t v = k + name.size() + 3, q = block.find('"', v);
    return q == std::string::npos ? "" : block.substr(v, q - v);
}

static void set_attr(std::string& block, const std::string& name, const std::string& value) {
    const size_t end = block.find('>');
    const size_t k = block.find(" " + name + "=\"");
    if (k != std::string::npos && (end == std::string::npos || k < end)) {
        const size_t v = k + name.size() + 3, q = block.find('"', v);
        if (q != std::string::npos) block.replace(v, q - v, value);
    }
}

std::string record(const std::string& xml, const std::string& path, const std::string& app, const std::string& exec,
                   std::time_t now, size_t max_entries) {
    const std::string href = xml_attr_escape(file_uri(path));
    const std::string t = iso_time(now);
    const std::string app_e = xml_attr_escape(app), exec_e = xml_attr_escape(exec);

    std::string head = HEADER;
    std::vector<std::string> blocks;
    std::string mine;                       // the existing entry for this file, if any
    if (!xml.empty()) {
        const size_t root = xml.find("<xbel"), tail = xml.rfind("</xbel>");
        if (root == std::string::npos || tail == std::string::npos || tail < root) return "";
        const size_t body = xml.find('>', root);
        if (body == std::string::npos || body > tail) return "";
        head = xml.substr(0, body + 1) + "\n";
        size_t pos = body + 1;
        for (;;) {
            const size_t b = xml.find("<bookmark ", pos);
            if (b == std::string::npos || b > tail) break;
            const size_t e = xml.find("</bookmark>", b);
            if (e == std::string::npos || e > tail) return "";
            std::string block = xml.substr(b, e + 11 - b);
            if (attr_of(block, "href") == href) mine = block;
            else blocks.push_back(block);
            pos = e + 11;
        }
    }

    const std::string app_entry = "<bookmark:application name=\"" + app_e + "\" exec=\"" + exec_e +
                                  "\" modified=\"" + t + "\" count=\"1\"/>";
    std::string entry;
    if (!mine.empty() && mine.find("</bookmark:applications>") != std::string::npos) {
        entry = mine;
        set_attr(entry, "modified", t);
        set_attr(entry, "visited", t);
        const size_t a = entry.find("<bookmark:application name=\"" + app_e + "\"");
        if (a != std::string::npos) {
            const size_t e = entry.find("/>", a);
            std::string one = entry.substr(a, e + 2 - a);
            const std::string c = attr_of(one, "count");
            int n = std::atoi(c.c_str());
            set_attr(one, "modified", t);
            set_attr(one, "count", std::to_string(n < 1 ? 1 : n + 1));
            entry.replace(a, e + 2 - a, one);
        } else {
            const size_t close = entry.find("</bookmark:applications>");
            entry.insert(close, "  " + app_entry + "\n          ");
        }
    } else {
        entry = "<bookmark href=\"" + href + "\" added=\"" + t + "\" modified=\"" + t + "\" visited=\"" + t + "\">\n"
                "    <info>\n"
                "      <metadata owner=\"http://freedesktop.org\">\n"
                "        <mime:mime-type type=\"" + xml_attr_escape(mime_for(path)) + "\"/>\n"
                "        <bookmark:applications>\n"
                "          " + app_entry + "\n"
                "        </bookmark:applications>\n"
                "      </metadata>\n"
                "    </info>\n"
                "  </bookmark>";
    }
    blocks.push_back(entry);
    while (blocks.size() > max_entries) blocks.erase(blocks.begin());

    std::string out = head;
    for (size_t i = 0; i < blocks.size(); ++i) out += "  " + blocks[i] + "\n";
    out += "</xbel>\n";
    return out;
}

std::string default_path() {
#if defined(_WIN32) || defined(__APPLE__)
    return "";
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && xdg[0] == '/') return std::string(xdg) + "/recently-used.xbel";
    const char* home = std::getenv("HOME");
    if (!home || !home[0]) return "";
    return std::string(home) + "/.local/share/recently-used.xbel";
#endif
}

#ifndef _WIN32
static void make_dirs(const std::string& file) {
    for (size_t i = 1; i < file.size(); ++i)
        if (file[i] == '/') ::mkdir(file.substr(0, i).c_str(), 0700);
}
#endif

bool add(const std::string& absolute_path) {
#ifdef _WIN32
    (void)absolute_path;
    return false;
#else
    const std::string file = default_path();
    if (file.empty() || absolute_path.empty() || absolute_path[0] != '/') return false;
    std::string xml;
    {
        std::ifstream in(file.c_str(), std::ios::binary);
        if (in) { std::ostringstream ss; ss << in.rdbuf(); xml = ss.str(); }
    }
    const std::string out = record(xml, absolute_path, "Flitpad", "flitpad %u", std::time(nullptr));
    if (out.empty()) return false;
    make_dirs(file);
    const std::string tmp = file + ".flitpad-tmp";
    {
        std::ofstream o(tmp.c_str(), std::ios::binary | std::ios::trunc);
        if (!o) return false;
        o << out;
        if (!o) { o.close(); std::remove(tmp.c_str()); return false; }
    }
    if (std::rename(tmp.c_str(), file.c_str()) != 0) { std::remove(tmp.c_str()); return false; }
    return true;
#endif
}

}  // namespace RecentFiles
