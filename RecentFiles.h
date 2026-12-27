// RecentFiles.h - the desktop's "recently used" list (freedesktop.org recently-used.xbel), the file
// GTK/Qt file dialogs and other editors read and write. Entries from other applications are kept.
// No FLTK; the XML handling is text-level, which is all this simple, fixed format needs.
#ifndef RECENT_FILES_H
#define RECENT_FILES_H

#include <ctime>
#include <string>

namespace RecentFiles {

std::string file_uri(const std::string& absolute_path);   // "file:///a/b%20c.txt" (percent-encoded)
std::string iso_time(std::time_t t);                      // "2026-12-27T14:59:00Z" (UTC)
std::string mime_for(const std::string& path);            // by extension; "text/plain" when unknown

// Returns `xml` (the current contents, possibly empty) with `path` recorded as just used by `app_name`:
// a new entry at the end, or the existing one moved to the end with its use count raised.
// At most `max_entries` are kept, dropping the oldest. Returns "" when `xml` is non-empty but not a
// usable xbel document (it is then left alone).
std::string record(const std::string& xml, const std::string& absolute_path, const std::string& app_name,
                   const std::string& exec, std::time_t now, size_t max_entries = 1000);

// Where the list lives: $XDG_DATA_HOME/recently-used.xbel or ~/.local/share/recently-used.xbel.
// "" on platforms without such a list (Windows, macOS).
std::string default_path();

// Reads, updates and rewrites the file (via a temporary file and rename). False if nothing was written.
bool add(const std::string& absolute_path);

}  // namespace RecentFiles

#endif
