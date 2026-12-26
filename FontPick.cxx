#include "FontPick.h"

namespace FontPick {

std::string normalize(const std::string& family) {
    std::string out;
    for (size_t i = 0; i < family.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(family[i]);
        if (c >= 'A' && c <= 'Z') out += static_cast<char>(c + 32);
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 128) out += static_cast<char>(c);
    }
    return out;
}

std::string primary_family(const std::string& family) {
    const size_t comma = family.find(',');
    return comma == std::string::npos ? family : family.substr(0, comma);
}

int find_family(const std::vector<std::string>& installed, const std::string& name) {
    const std::string want = normalize(name);
    if (want.empty()) return -1;
    for (size_t i = 0; i < installed.size(); ++i)
        if (normalize(installed[i]) == want) return static_cast<int>(i);
    for (size_t i = 0; i < installed.size(); ++i)
        if (normalize(primary_family(installed[i])) == want) return static_cast<int>(i);
    return -1;
}

int pick_first(const std::vector<std::string>& installed, const std::vector<std::string>& prefs, std::string* picked) {
    for (size_t p = 0; p < prefs.size(); ++p) {
        const int i = find_family(installed, prefs[p]);
        if (i >= 0) {
            if (picked) *picked = installed[static_cast<size_t>(i)];
            return i;
        }
    }
    return -1;
}

bool is_monospace(const std::vector<int>& widths) {
    if (widths.size() < 2 || widths[0] <= 0) return false;
    for (size_t i = 1; i < widths.size(); ++i)
        if (widths[i] != widths[0]) return false;
    return true;
}

bool is_auto(const std::string& name) {
    const std::string n = normalize(name);
    return n.empty() || n == "auto" || n == "courier";
}

const std::vector<std::string>& default_mono() {
#if defined(_WIN32)
    static const std::vector<std::string> v = {"Cascadia Mono", "Cascadia Code", "JetBrains Mono", "Consolas", "Lucida Console"};
#elif defined(__APPLE__)
    static const std::vector<std::string> v = {"SF Mono", "Menlo", "Monaco"};
#else
    static const std::vector<std::string> v;
#endif
    return v;
}

const std::vector<std::string>& default_ui() {
#if defined(_WIN32)
    static const std::vector<std::string> v = {"Segoe UI"};
#elif defined(__APPLE__)
    static const std::vector<std::string> v = {"Helvetica Neue"};
#else
    static const std::vector<std::string> v;
#endif
    return v;
}

}  // namespace FontPick
