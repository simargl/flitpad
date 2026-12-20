// ProjectIndex.h - file listing (quick open) and text search (search in files) for a folder tree.
#ifndef PROJECT_INDEX_H
#define PROJECT_INDEX_H

#include <string>
#include <vector>

namespace ProjectIndex {

// Every file below `root` as a path relative to it ('/' separators, sorted). Skips hidden
// folders, node_modules and __pycache__, and stops at `max_files`.
std::vector<std::string> list_files(const std::string& root, size_t max_files = 30000);

struct Hit {
    std::string path;    // relative to the root
    int line;            // 1-based
    std::string text;    // the line, trimmed and shortened
};

struct SearchResult {
    std::vector<Hit> hits;
    int files_searched;
    bool truncated;      // stopped at max_hits or the time limit
};

// Plain-text search in `files` (relative to `root`). Binary and very large files are skipped.
SearchResult search(const std::string& root, const std::vector<std::string>& files, const std::string& query,
                    bool match_case, size_t max_hits = 500, double time_limit_seconds = 4.0);

}  // namespace ProjectIndex

#endif
