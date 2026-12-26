#include "ChooserLogic.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <set>

namespace ChooserLogic {
namespace {

std::string lower(const std::string& s) {
    std::string r = s;
    for (size_t i = 0; i < r.size(); ++i) r[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(r[i])));
    return r;
}

}  // namespace

std::string format_size(long long b) {
    char buf[32];
    if (b < 1024) std::snprintf(buf, sizeof buf, "%lld B", b);
    else if (b < 1024LL * 1024) std::snprintf(buf, sizeof buf, "%.1f KB", b / 1024.0);
    else if (b < 1024LL * 1024 * 1024) std::snprintf(buf, sizeof buf, "%.1f MB", b / (1024.0 * 1024));
    else std::snprintf(buf, sizeof buf, "%.1f GB", b / (1024.0 * 1024 * 1024));
    return buf;
}

std::string format_time(long long mtime) {
    if (mtime <= 0) return std::string();
    const time_t t = static_cast<time_t>(mtime);
    const struct tm* tm = std::localtime(&t);
    if (!tm) return std::string();
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", tm);
    return buf;
}

bool is_binary_name(const std::string& name) {
    static const std::set<std::string> bin = {
        "png", "jpg", "jpeg", "gif", "bmp", "ico", "icns", "tif", "tiff", "webp", "psd", "xcf", "heic",
        "zip", "tar", "gz", "bz2", "xz", "zst", "7z", "rar", "jar", "war", "deb", "rpm", "apk", "iso", "dmg", "img",
        "exe", "dll", "so", "dylib", "o", "obj", "a", "lib", "bin", "class", "pyc", "pyo", "wasm", "ko",
        "mp3", "mp4", "mkv", "avi", "mov", "wav", "flac", "ogg", "webm", "m4a", "aac",
        "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "odt", "ods", "odp", "epub",
        "ttf", "otf", "woff", "woff2", "eot", "db", "sqlite", "sqlite3", "pak", "dat"};
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) return false;
    return bin.count(lower(name.substr(dot + 1))) != 0;
}

std::string normalize(const std::string& path) {
    std::string s = path;
    for (size_t i = 0; i < s.size(); ++i) if (s[i] == '\\') s[i] = '/';
    std::string prefix;
    size_t i = 0;
    if (s.size() >= 2 && s[1] == ':' && std::isalpha(static_cast<unsigned char>(s[0]))) { prefix = s.substr(0, 2); i = 2; }
    const bool abs = i < s.size() && s[i] == '/';
    std::vector<std::string> parts;
    size_t pos = i;
    while (pos <= s.size()) {
        size_t e = s.find('/', pos);
        if (e == std::string::npos) e = s.size();
        const std::string part = s.substr(pos, e - pos);
        if (part == "..") {
            if (!parts.empty() && parts.back() != "..") parts.pop_back();
            else if (!abs) parts.push_back("..");
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        pos = e + 1;
    }
    std::string r = prefix + (abs ? "/" : "");
    for (size_t k = 0; k < parts.size(); ++k) { if (k) r += '/'; r += parts[k]; }
    if (parts.empty() && !abs) r += ".";
    if (!parts.empty() && s.size() > i && s[s.size() - 1] == '/') r += '/';
    return r;
}

std::string parent_dir(const std::string& dir) {
    std::string p = normalize(dir + "/..");
    if (p.empty() || p[p.size() - 1] != '/') p += '/';
    return p;
}

bool looks_like_path(const std::string& t) {
    if (t.empty()) return false;
    if (t.find('/') != std::string::npos || t.find('\\') != std::string::npos) return true;
    if (t[0] == '~') return true;
    return t.size() >= 2 && t[1] == ':' && std::isalpha(static_cast<unsigned char>(t[0]));
}

std::string resolve(const std::string& cwd, const std::string& text, const std::string& home) {
    std::string t = text;
    if (!t.empty() && t[0] == '~' && (t.size() == 1 || t[1] == '/' || t[1] == '\\')) t = home + t.substr(1);
    const bool abs = !t.empty() && (t[0] == '/' || t[0] == '\\' ||
                                    (t.size() >= 2 && t[1] == ':' && std::isalpha(static_cast<unsigned char>(t[0]))));
    return normalize(abs ? t : cwd + "/" + t);
}

bool matches_filter(const std::string& name, const std::string& filter) {
    if (filter.empty()) return true;
    return lower(name).find(lower(filter)) != std::string::npos;
}

void sort_entries(std::vector<Entry>& v, SortKey key, bool asc) {
    size_t first = (!v.empty() && v[0].name == "..") ? 1 : 0;
    std::stable_sort(v.begin() + static_cast<long>(first), v.end(), [key, asc](const Entry& a, const Entry& b) {
        if (a.is_dir != b.is_dir) return a.is_dir;                       // folders always first
        int c = 0;
        if (key == BY_SIZE && !a.is_dir) c = (a.size < b.size) ? -1 : (a.size > b.size ? 1 : 0);
        else if (key == BY_DATE) c = (a.mtime < b.mtime) ? -1 : (a.mtime > b.mtime ? 1 : 0);
        if (c == 0) {
            const std::string la = lower(a.name), lb = lower(b.name);
            c = la < lb ? -1 : (la > lb ? 1 : (a.name < b.name ? -1 : (a.name > b.name ? 1 : 0)));
            if (key == BY_NAME && !asc) c = -c;
            return c < 0;
        }
        return asc ? c < 0 : c > 0;
    });
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static std::string url_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && hex_value(s[i + 1]) >= 0 && hex_value(s[i + 2]) >= 0) {
            out += static_cast<char>(hex_value(s[i + 1]) * 16 + hex_value(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::vector<Bookmark> parse_gtk_bookmarks(const std::string& content) {
    std::vector<Bookmark> result;
    size_t pos = 0;
    while (pos <= content.size()) {
        size_t eol = content.find('\n', pos);
        std::string line = content.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
        pos = eol == std::string::npos ? content.size() + 1 : eol + 1;
        while (!line.empty() && (line[line.size() - 1] == '\r' || line[line.size() - 1] == ' ' || line[line.size() - 1] == '\t')) line.erase(line.size() - 1);
        while (!line.empty() && (line[0] == ' ' || line[0] == '\t')) line.erase(0, 1);
        if (line.empty() || line[0] == '#') continue;
        const size_t sp = line.find(' ');
        std::string url = line.substr(0, sp);
        std::string label = sp == std::string::npos ? std::string() : line.substr(sp + 1);
        static const std::string prefix = "file://";
        if (url.compare(0, prefix.size(), prefix) != 0) continue;
        url.erase(0, prefix.size());
        if (url.compare(0, 9, "localhost") == 0) url.erase(0, 9);
        if (url.empty() || url[0] != '/') continue;
        std::string path = normalize(url_decode(url));
        if (path.size() > 1 && path[path.size() - 1] == '/') path.erase(path.size() - 1);
        if (path.empty()) continue;
        if (label.empty()) {
            const size_t slash = path.find_last_of('/');
            label = path == "/" ? std::string("/") : path.substr(slash + 1);
        }
        Bookmark b;
        b.label = label;
        b.path = path;
        result.push_back(b);
    }
    return result;
}

}  // namespace ChooserLogic
