#include "ProjectIndex.h"

#include <FL/filename.H>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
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

unsigned char lc(unsigned char c) { return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + 32) : c; }

// Case-insensitive (ASCII) search for the already lower-cased `nd` in h[0..n), starting at `from`.
// No lower-cased copy of the file is made: it jumps between the lower- and upper-case spellings of the
// first character with memchr, which is several times faster than lower-casing every file first.
size_t find_ci(const char* h, size_t n, const std::string& nd, size_t from) {
    const size_t m = nd.size();
    if (m == 0 || n < m || from > n - m) return std::string::npos;
    const size_t last = n - m;                       // last position where the needle can start
    const int lo = static_cast<unsigned char>(nd[0]);
    const int up = (lo >= 'a' && lo <= 'z') ? lo - 32 : lo;
    const char *na = nullptr, *nb = nullptr;          // next lower / upper candidate, found once and kept
    bool a_end = false, b_end = (up == lo);
    size_t i = from;
    while (i <= last) {
        if (!a_end && (!na || na < h + i)) { na = static_cast<const char*>(std::memchr(h + i, lo, last - i + 1)); a_end = !na; }
        if (!b_end && (!nb || nb < h + i)) { nb = static_cast<const char*>(std::memchr(h + i, up, last - i + 1)); b_end = !nb; }
        const char* c = na;
        if (nb && (!c || nb < c)) c = nb;
        if (!c) return std::string::npos;
        const size_t p = static_cast<size_t>(c - h);
        size_t k = 1;
        while (k < m && lc(static_cast<unsigned char>(h[p + k])) == static_cast<unsigned char>(nd[k])) ++k;
        if (k == m) return p;
        i = p + 1;
    }
    return std::string::npos;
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

    std::string data;                                  // reused for every file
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
        data.assign(static_cast<size_t>(size), '\0');
        if (size > 0) in.read(&data[0], size);
        if (std::memchr(data.data(), 0, std::min<size_t>(data.size(), 4000))) continue;   // binary
        ++res.files_searched;

        // (match_case: plain find; otherwise find_ci on the original data, no lower-cased copy)
        size_t pos = match_case ? data.find(needle) : find_ci(data.data(), data.size(), needle, 0);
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
            if (line_end >= data.size()) break;
            pos = match_case ? data.find(needle, line_end) : find_ci(data.data(), data.size(), needle, line_end);   // next line; one hit per line is enough
        }
    }
    return res;
}

}  // namespace ProjectIndex
