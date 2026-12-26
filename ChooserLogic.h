// ChooserLogic.h - the parts of the file chooser that need no GUI: path arithmetic, sorting,
// filtering and formatting. Covered by tests/test_chooser.cxx.
#ifndef CHOOSER_LOGIC_H
#define CHOOSER_LOGIC_H

#include <string>
#include <vector>

namespace ChooserLogic {

struct Entry {
    std::string name;       // without a trailing slash; ".." for the parent row
    bool is_dir = false;
    long long size = 0;
    long long mtime = 0;    // seconds since the epoch, 0 = unknown
};

enum SortKey { BY_NAME, BY_SIZE, BY_DATE };

// "1.5 MB", "812 B" ...
std::string format_size(long long bytes);
// "2026-12-20 11:46", or "" for 0
std::string format_time(long long mtime);
// By extension only: images, archives, executables, media, office files ...
bool is_binary_name(const std::string& name);
// Absolute path with "/" separators and no "." / ".." / duplicate slashes. A trailing slash is kept.
std::string normalize(const std::string& path);
// "/a/b/" -> "/a/"; the root stays the root. The result ends with "/".
std::string parent_dir(const std::string& dir);
// What a typed path means: "~/x", an absolute path, or one relative to `cwd`.
std::string resolve(const std::string& cwd, const std::string& text, const std::string& home);
// True for text that is a path rather than a name to filter by ("a/b", "~", "C:...").
bool looks_like_path(const std::string& text);
// Case-insensitive substring; an empty filter matches everything.
bool matches_filter(const std::string& name, const std::string& filter);
// Directories first, then by `key`. A ".." entry at the front stays there.
void sort_entries(std::vector<Entry>& entries, SortKey key, bool ascending);

// The folders listed in a GTK bookmarks file (~/.config/gtk-3.0/bookmarks): one "file:///path Label"
// per line. The path is URL-decoded and normalised without a trailing slash; the label defaults to the
// folder name. Lines that are not local file URLs are skipped.
struct Bookmark { std::string label, path; };
std::vector<Bookmark> parse_gtk_bookmarks(const std::string& content);

}  // namespace ChooserLogic

#endif
