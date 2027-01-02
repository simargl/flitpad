#include "TextFile.h"

#include "Encoding.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#ifndef _WIN32
#include <climits>
#include <unistd.h>
#endif

namespace TextFile {

static bool read_impl(const std::string& path, std::string& text, bool& crlf, std::string& encoding, std::string& error,
                      size_t max_bytes, bool convert);

bool read(const std::string& path, std::string& text, bool& crlf, std::string& error, size_t max_bytes) {
    std::string enc = Encoding::UTF8;   // the old entry point: UTF-8 as it is (binary and odd bytes untouched)
    return read_impl(path, text, crlf, enc, error, max_bytes, false);
}

bool read(const std::string& path, std::string& text, bool& crlf, std::string& encoding, std::string& error, size_t max_bytes) {
    return read_impl(path, text, crlf, encoding, error, max_bytes, true);
}

static bool read_impl(const std::string& path, std::string& text, bool& crlf, std::string& encoding, std::string& error,
                      size_t max_bytes, bool convert) {
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file.is_open()) {
        error = "Could not open file:\n" + path;
        return false;
    }
    file.seekg(0, std::ios::end);
    const std::streamoff size = file.tellg();
    if (size > 0 && static_cast<unsigned long long>(size) > max_bytes) {
        error = "This file is too large to edit here (" + std::to_string(static_cast<long long>(size) / (1024 * 1024)) +
                " MB):\n" + path;
        return false;
    }
    file.seekg(0, std::ios::beg);
    std::stringstream stream;
    stream << file.rdbuf();
    std::string content = stream.str();

    if (convert) {
        if (!Encoding::known(encoding)) encoding = Encoding::detect(content);
        const bool wide = encoding == Encoding::UTF16LE || encoding == Encoding::UTF16BE;
        if (!wide && content.find('\0') != std::string::npos) {
            error = "This looks like a binary file, not text:\n" + path;
            return false;
        }
        content = Encoding::decode(content, encoding);
    }
    if (content.find('\0') != std::string::npos) {
        error = "This looks like a binary file, not text:\n" + path;
        return false;
    }
    crlf = content.find("\r\n") != std::string::npos;
    content.erase(std::remove(content.begin(), content.end(), '\r'), content.end());
    text.swap(content);
    return true;
}

bool write(const std::string& path, const std::string& text, bool crlf, std::string& error) {
    return write(path, text, crlf, Encoding::UTF8, error);
}

bool write(const std::string& path, const std::string& text, bool crlf, const std::string& encoding, std::string& error) {
    std::string content = text;
    if (!content.empty() && content[content.size() - 1] != '\n') content += '\n';

    if (crlf) {
        std::string converted;
        converted.reserve(content.size() + content.size() / 16);
        for (size_t i = 0; i < content.size(); ++i) {
            if (content[i] == '\n') converted += '\r';
            converted += content[i];
        }
        content.swap(converted);
    }
    if (encoding != Encoding::UTF8) {
        std::string raw, bad;
        if (!Encoding::encode(content, encoding, raw, bad)) {
            error = "The character " + bad + " can't be stored as " + encoding + ".\nSet the encoding to UTF-8 (palette: \"Encoding: Save as UTF-8\") and save again.";
            return false;
        }
        content.swap(raw);
    }

    // Safe save: write a temporary file next to the target and rename it over the target,
    // so a crash or full disk in the middle never leaves a half-written file. Symlinks are
    // followed and the permissions kept. Where that is not possible (read-only folder,
    // Windows), fall back to writing the file in place.
#ifndef _WIN32
    {
        char resolved[PATH_MAX];
        std::string target = path;
        if (realpath(path.c_str(), resolved)) target = resolved;
        struct stat st;
        const bool exists = stat(target.c_str(), &st) == 0;
        if (!exists || S_ISREG(st.st_mode)) {
            const std::string temp = target + ".flitpad-tmp";
            bool opened = false, ok = false;
            {
                std::ofstream out(temp.c_str(), std::ios::binary | std::ios::trunc);
                opened = out.is_open();
                if (opened) {
                    out.write(content.data(), static_cast<std::streamsize>(content.size()));
                    out.flush();
                    ok = static_cast<bool>(out);
                }
            }
            if (opened && !ok) {   // most likely a full disk: the original stays untouched
                std::remove(temp.c_str());
                error = "Could not save file (disk full?):\n" + path;
                return false;
            }
            if (ok) {
                if (exists) chmod(temp.c_str(), st.st_mode & 07777);
                if (std::rename(temp.c_str(), target.c_str()) == 0) return true;
                std::remove(temp.c_str());
            }
        }
    }
#endif
    std::ofstream file(path.c_str(), std::ios::binary);
    if (!file.is_open()) {
        error = "Could not save file:\n" + path;
        return false;
    }
    file << content;
    file.close();
    if (!file) {
        error = "Could not save file (disk full?):\n" + path;
        return false;
    }
    return true;
}

long long modified_time(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return static_cast<long long>(st.st_mtime);
}

}  // namespace TextFile
