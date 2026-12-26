#ifndef RECOVERY_H
#define RECOVERY_H

// Crash recovery: unsaved text is copied now and then into a hidden folder, one
// snapshot file per tab, and offered again on the next start. No FLTK in here.
//
// Snapshot file: a few "key: value" header lines, an empty line, then exactly
// `size` bytes of text. A file cut short (power loss while writing) fails the
// size check and is ignored; files are also written to a temporary name and
// renamed, so a half-written snapshot never replaces a good one.

#include <string>
#include <vector>

namespace Recovery {

struct Snapshot {
    std::string path;        // the tab's file path (for an untitled tab: where it would be created)
    bool untitled = false;   // Ctrl+N tab that was never saved
    bool crlf = false;
    long long mtime = 0;     // modification time of the file on disk when the snapshot was taken (0: none)
    int cursor = 0;          // byte offset of the caret
    int order = 0;           // tab position, so tabs come back in the same order
    std::string text;
};

// The snapshot file name for a tab path (hex hash, so any path is safe to use).
std::string file_name_for(const std::string& path);

// Creates `dir` if needed and writes the snapshot atomically.
bool write(const std::string& dir, const Snapshot& snap);

// All readable snapshots, sorted by `order`. Corrupt or truncated files are skipped.
std::vector<Snapshot> load_all(const std::string& dir);

void remove_one(const std::string& dir, const std::string& path);
// Deletes every snapshot (and leftover temporary file) and the folder itself if it is empty.
void remove_all(const std::string& dir);

}  // namespace Recovery

#endif
