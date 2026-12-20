#include "ProjectIndex.h"

#include <FL/filename.H>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace ProjectIndex {

namespace {

std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    return (a[a.size() - 1] == '/') ? a + b : a + "/" + b;
}

bool skip_dir(const std::string& name) {
    return (!name.empty() && name[0] == '.') || name == "node_modules" || name == "__pycache__";
}

void walk(const std::string& root, const std::string& rel, int depth, size_t max_files, std::vector<std::string>& out) {
    if (depth > 12 || out.size() >= max_files) return;
    dirent** list = nullptr;
    const int n = fl_filename_list(join(root, rel).c_str(), &list, fl_casenumericsort);
    if (n <= 0) return;
    std::vector<std::string> dirs;
    for (int i = 0; i < n; ++i) {
        if (!list[i]) continue;
        std::string name = list[i]->d_name;
        std::free(list[i]);
        if (name == "." || name == ".." || name == "./" || name == "../") continue;
        const bool slash = !name.empty() && name[name.size() - 1] == '/';
        if (slash) name.erase(name.size() - 1);
        if (name.empty()) continue;
        const std::string r = rel.empty() ? name : rel + "/" + name;
        if (slash || fl_filename_isdir(join(root, r).c_str())) {
            if (!skip_dir(name)) dirs.push_back(r);
        } else if (out.size() < max_files) {
            out.push_back(r);
        }
    }
    std::free(list);
    for (size_t i = 0; i < dirs.size() && out.size() < max_files; ++i) walk(root, dirs[i], depth + 1, max_files, out);
}

std::string lower(std::string s) {
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = static_cast<char>(s[i] - 'A' + 'a');
    return s;
}

}  // namespace

std::vector<std::string> list_files(const std::string& root, size_t max_files) {
    std::vector<std::string> out;
    walk(root, "", 0, max_files, out);
    std::sort(out.begin(), out.end());
    return out;
}

SearchResult search(const std::string& root, const std::vector<std::string>& files, const std::string& query,
                    bool match_case, size_t max_hits, double time_limit_seconds) {
    SearchResult res;
    res.files_searched = 0;
    res.truncated = false;
    if (query.empty()) return res;

    const std::string needle = match_case ? query : lower(query);
    const auto start = std::chrono::steady_clock::now();

    for (size_t f = 0; f < files.size(); ++f) {
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > time_limit_seconds) {
            res.truncated = true;
            break;
        }
        std::ifstream in(join(root, files[f]).c_str(), std::ios::binary);
        if (!in) continue;
        in.seekg(0, std::ios::end);
        const std::streamoff size = in.tellg();
        if (size < 0 || size > 2 * 1024 * 1024) continue;
        in.seekg(0, std::ios::beg);
        std::string data(static_cast<size_t>(size), '\0');
        if (size > 0) in.read(&data[0], size);
        if (data.find('\0', 0) != std::string::npos && data.find('\0') < 4000) continue;   // binary
        ++res.files_searched;

        const std::string hay = match_case ? data : lower(data);
        size_t pos = hay.find(needle);
        if (pos == std::string::npos) continue;
        int line = 1;
        size_t line_start = 0, counted = 0;
        while (pos != std::string::npos) {
            for (size_t i = counted; i < pos; ++i) {
                if (data[i] == '\n') { ++line; line_start = i + 1; }
            }
            counted = pos;
            size_t line_end = data.find('\n', pos);
            if (line_end == std::string::npos) line_end = data.size();
            std::string text = data.substr(line_start, line_end - line_start);
            while (!text.empty() && (text[text.size() - 1] == '\r' || text[text.size() - 1] == ' ' || text[text.size() - 1] == '\t')) text.erase(text.size() - 1);
            size_t b = 0;
            while (b < text.size() && (text[b] == ' ' || text[b] == '\t')) ++b;
            text.erase(0, b);
            if (text.size() > 200) text = text.substr(0, 200);
            Hit h;
            h.path = files[f]; h.line = line; h.text = text;
            res.hits.push_back(h);
            if (res.hits.size() >= max_hits) { res.truncated = true; return res; }
            pos = hay.find(needle, line_end);          // next line; one hit per line is enough
            if (line_end >= hay.size()) break;
        }
    }
    return res;
}

}  // namespace ProjectIndex
