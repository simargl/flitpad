#include "Recovery.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <sys/types.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace Recovery {

static const char* const MAGIC = "FLITPAD-RECOVERY 1";
static const char* const SUFFIX = ".rec";

std::string file_name_for(const std::string& path) {
    unsigned long long h = 1469598103934665603ULL;   // FNV-1a, 64 bit
    for (size_t i = 0; i < path.size(); ++i) {
        h ^= static_cast<unsigned char>(path[i]);
        h *= 1099511628211ULL;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx%s", h, SUFFIX);
    return buf;
}

static bool make_dir(const std::string& dir) {
#ifdef _WIN32
    return _mkdir(dir.c_str()) == 0 || errno == EEXIST;
#else
    return mkdir(dir.c_str(), 0700) == 0 || errno == EEXIST;
#endif
}

static bool replace_file(const std::string& from, const std::string& to) {
#ifdef _WIN32
    return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return std::rename(from.c_str(), to.c_str()) == 0;
#endif
}

bool write(const std::string& dir, const Snapshot& s) {
    if (!make_dir(dir)) return false;
    const std::string final_path = dir + "/" + file_name_for(s.path);
    const std::string temp_path = final_path + ".tmp";
    {
        std::ofstream out(temp_path.c_str(), std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        std::string path_line = s.path;   // a path never contains a newline; guard anyway
        std::replace(path_line.begin(), path_line.end(), '\n', ' ');
        std::replace(path_line.begin(), path_line.end(), '\r', ' ');
        out << MAGIC << "\n"
            << "path: " << path_line << "\n"
            << "untitled: " << (s.untitled ? 1 : 0) << "\n"
            << "crlf: " << (s.crlf ? 1 : 0) << "\n"
            << "mtime: " << s.mtime << "\n"
            << "cursor: " << s.cursor << "\n"
            << "order: " << s.order << "\n"
            << "size: " << s.text.size() << "\n\n";
        out.write(s.text.data(), static_cast<std::streamsize>(s.text.size()));
        out.flush();
        if (!out) { out.close(); std::remove(temp_path.c_str()); return false; }
    }
    if (!replace_file(temp_path, final_path)) { std::remove(temp_path.c_str()); return false; }
    return true;
}

static bool parse(const std::string& data, Snapshot& s) {
    size_t pos = data.find('\n');
    if (pos == std::string::npos || data.compare(0, pos, MAGIC) != 0) return false;
    ++pos;
    bool have_path = false, have_size = false;
    unsigned long long size = 0;
    for (;;) {
        const size_t eol = data.find('\n', pos);
        if (eol == std::string::npos) return false;
        if (eol == pos) { ++pos; break; }   // empty line: header ends
        const std::string line = data.substr(pos, eol - pos);
        pos = eol + 1;
        const size_t colon = line.find(": ");
        if (colon == std::string::npos) continue;
        const std::string key = line.substr(0, colon), value = line.substr(colon + 2);
        if (key == "path") { s.path = value; have_path = !value.empty(); }
        else if (key == "untitled") s.untitled = value == "1";
        else if (key == "crlf") s.crlf = value == "1";
        else if (key == "mtime") s.mtime = std::atoll(value.c_str());
        else if (key == "cursor") s.cursor = std::max(0, std::atoi(value.c_str()));
        else if (key == "order") s.order = std::atoi(value.c_str());
        else if (key == "size") {
            if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos || value.size() > 12) return false;
            size = std::strtoull(value.c_str(), nullptr, 10);
            have_size = true;
        }
    }
    if (!have_path || !have_size) return false;
    if (data.size() - pos != size) return false;   // truncated (or padded) file
    s.text.assign(data, pos, std::string::npos);
    if (s.cursor > static_cast<long long>(s.text.size())) s.cursor = static_cast<int>(s.text.size());
    return true;
}

static std::vector<std::string> list_names(const std::string& dir) {
    std::vector<std::string> names;
    DIR* d = opendir(dir.c_str());
    if (!d) return names;
    while (struct dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
    }
    closedir(d);
    return names;
}

static bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::vector<Snapshot> load_all(const std::string& dir) {
    std::vector<Snapshot> result;
    const std::vector<std::string> names = list_names(dir);
    for (size_t i = 0; i < names.size(); ++i) {
        if (!ends_with(names[i], SUFFIX)) continue;
        std::ifstream in((dir + "/" + names[i]).c_str(), std::ios::binary);
        if (!in.is_open()) continue;
        std::stringstream ss;
        ss << in.rdbuf();
        Snapshot s;
        if (parse(ss.str(), s)) result.push_back(s);
    }
    std::stable_sort(result.begin(), result.end(), [](const Snapshot& a, const Snapshot& b) {
        return a.order != b.order ? a.order < b.order : a.path < b.path;
    });
    return result;
}

void remove_one(const std::string& dir, const std::string& path) {
    std::remove((dir + "/" + file_name_for(path)).c_str());
}

void remove_all(const std::string& dir) {
    const std::vector<std::string> names = list_names(dir);
    for (size_t i = 0; i < names.size(); ++i)
        if (ends_with(names[i], SUFFIX) || ends_with(names[i], std::string(SUFFIX) + ".tmp"))
            std::remove((dir + "/" + names[i]).c_str());
#ifdef _WIN32
    _rmdir(dir.c_str());
#else
    rmdir(dir.c_str());   // only succeeds when empty
#endif
}

}  // namespace Recovery
