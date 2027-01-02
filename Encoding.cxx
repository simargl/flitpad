#include "Encoding.h"

#include <cerrno>
#include <cstring>

#include "EncodingTables.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <iconv.h>
#endif

namespace Encoding {

const char* const UTF8 = "UTF-8";
const char* const UTF8_BOM = "UTF-8 BOM";
const char* const UTF16LE = "UTF-16 LE";
const char* const UTF16BE = "UTF-16 BE";
const char* const UTF32LE = "UTF-32 LE";
const char* const UTF32BE = "UTF-32 BE";
const char* const CP1252 = "Windows-1252";
const char* const CP1250 = "Windows-1250";
const char* const CP1251 = "Windows-1251";
const char* const ISO88592 = "ISO-8859-2";
const char* const ISO88595 = "ISO-8859-5";

namespace {

// Encodings the system converts for us.
struct Backend {
    const char* name;
    const char* group;
    const char* iconv_name;
    unsigned win_cp;          // Windows code page
};
const Backend backends[] = {
    {"GB18030", "East Asian", "GB18030", 54936},
    {"GBK", "East Asian", "GBK", 936},
    {"GB2312", "East Asian", "GB2312", 936},
    {"Big5", "East Asian", "BIG5", 950},
    {"Big5-HKSCS", "East Asian", "BIG5-HKSCS", 950},
    {"Shift_JIS", "East Asian", "SHIFT_JIS", 932},
    {"EUC-JP", "East Asian", "EUC-JP", 20932},
    {"ISO-2022-JP", "East Asian", "ISO-2022-JP", 50220},
    {"EUC-KR", "East Asian", "EUC-KR", 51949},
    {"UHC", "East Asian", "CP949", 949},
    {"UTF-7", "Unicode", "UTF-7", 65000},
};
const int backend_count = static_cast<int>(sizeof(backends) / sizeof(backends[0]));

const Backend* find_backend(const std::string& name) {
    for (int i = 0; i < backend_count; ++i)
        if (name == backends[i].name) return &backends[i];
    return 0;
}

const unsigned short* single_byte_table(const std::string& enc) {
    for (int i = 0; i < tables::single_byte_count; ++i)
        if (enc == tables::single_byte[i].name) return tables::single_byte[i].hi;
    return 0;
}

bool backend_available(const Backend& b) {
#ifdef _WIN32
    return IsValidCodePage(b.win_cp) != 0;
#else
    iconv_t cd = iconv_open("UTF-8", b.iconv_name);
    if (cd == reinterpret_cast<iconv_t>(-1)) return false;
    iconv_close(cd);
    return true;
#endif
}

void put_utf8(std::string& out, unsigned cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Reads one UTF-8 character at s[i]; returns its length (0 if invalid) and the code point.
size_t get_utf8(const std::string& s, size_t i, unsigned& cp) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    size_t n;
    unsigned min;
    if (c < 0x80) { cp = c; return 1; }
    if (c >= 0xC2 && c <= 0xDF) { n = 2; cp = c & 0x1F; min = 0x80; }
    else if (c >= 0xE0 && c <= 0xEF) { n = 3; cp = c & 0x0F; min = 0x800; }
    else if (c >= 0xF0 && c <= 0xF4) { n = 4; cp = c & 0x07; min = 0x10000; }
    else return 0;
    if (i + n > s.size()) return 0;
    for (size_t k = 1; k < n; ++k) {
        const unsigned char d = static_cast<unsigned char>(s[i + k]);
        if ((d & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (d & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return n;
}

unsigned unit16(const std::string& s, size_t i, bool le) {
    const unsigned a = static_cast<unsigned char>(s[i]), b = static_cast<unsigned char>(s[i + 1]);
    return le ? (a | (b << 8)) : ((a << 8) | b);
}

unsigned unit32(const std::string& s, size_t i, bool le) {
    unsigned v = 0;
    for (int k = 0; k < 4; ++k) {
        const unsigned b = static_cast<unsigned char>(s[i + (le ? 3 - k : k)]);
        v = (v << 8) | b;
    }
    return v;
}

#ifndef _WIN32
// iconv()'s second argument is `char**` on glibc and `const char**` elsewhere; this takes either.
template <class P>
size_t call_iconv(size_t (*f)(iconv_t, P, size_t*, char**, size_t*), iconv_t cd, char** in, size_t* il, char** out, size_t* ol) {
    return f(cd, (P)in, il, out, ol);
}
#endif

// System conversion: UTF-8 -> the encoding (to_utf8 false) or back.
bool system_convert(const Backend& b, const std::string& in_text, bool to_utf8, std::string& out, std::string& bad) {
    out.clear();
    bad.clear();
#ifdef _WIN32
    if (to_utf8) {
        const int wn = MultiByteToWideChar(b.win_cp, 0, in_text.data(), static_cast<int>(in_text.size()), 0, 0);
        if (wn <= 0) return in_text.empty();
        std::wstring w(static_cast<size_t>(wn), L'\0');
        MultiByteToWideChar(b.win_cp, 0, in_text.data(), static_cast<int>(in_text.size()), &w[0], wn);
        const int un = WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, 0, 0, 0, 0);
        out.assign(static_cast<size_t>(un), '\0');
        if (un > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, &out[0], un, 0, 0);
        return true;
    }
    const int wn = MultiByteToWideChar(CP_UTF8, 0, in_text.data(), static_cast<int>(in_text.size()), 0, 0);
    if (wn <= 0) return in_text.empty();
    std::wstring w(static_cast<size_t>(wn), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, in_text.data(), static_cast<int>(in_text.size()), &w[0], wn);
    BOOL used_default = FALSE;
    const bool can_report = b.win_cp != 50220 && b.win_cp != 54936 && b.win_cp != 65000 && b.win_cp != 20932 && b.win_cp != 51949;
    const int bn = WideCharToMultiByte(b.win_cp, 0, w.data(), wn, 0, 0, 0, 0);
    out.assign(static_cast<size_t>(bn), '\0');
    if (bn > 0) WideCharToMultiByte(b.win_cp, 0, w.data(), wn, &out[0], bn, 0, can_report ? &used_default : 0);
    if (used_default) { out.clear(); bad = "?"; return false; }
    return true;
#else
    iconv_t cd = to_utf8 ? iconv_open("UTF-8", b.iconv_name) : iconv_open(b.iconv_name, "UTF-8");
    if (cd == reinterpret_cast<iconv_t>(-1)) { bad = "?"; return false; }
    std::string src = in_text;
    char* in = src.empty() ? 0 : &src[0];
    size_t in_left = src.size();
    char buf[8192];
    bool ok = true;
    while (in_left > 0) {
        char* o = buf;
        size_t ol = sizeof buf;
        const size_t r = call_iconv(iconv, cd, &in, &in_left, &o, &ol);
        out.append(buf, static_cast<size_t>(o - buf));
        if (r != static_cast<size_t>(-1)) continue;
        if (errno == E2BIG) continue;
        if (to_utf8) {   // a byte sequence the encoding doesn't have
            out += "\xEF\xBF\xBD";
            if (in_left > 0) { ++in; --in_left; }
            continue;
        }
        unsigned cp;   // a character it can't store
        const size_t at = static_cast<size_t>(in - src.data());
        size_t n = get_utf8(src, at, cp);
        if (n == 0) n = 1;
        bad.assign(src, at, n);
        ok = false;
        break;
    }
    if (ok) {   // stateful encodings (ISO-2022-JP) end with a reset sequence
        char* o = buf;
        size_t ol = sizeof buf;
        iconv(cd, 0, 0, &o, &ol);
        out.append(buf, static_cast<size_t>(o - buf));
    }
    iconv_close(cd);
    if (!ok) out.clear();
    return ok;
#endif
}

}  // namespace

const std::vector<Info>& all() {
    static std::vector<Info> list;
    if (list.empty()) {
        static const char* const unicode[] = {UTF8, UTF8_BOM, UTF16LE, UTF16BE, UTF32LE, UTF32BE};
        for (size_t i = 0; i < sizeof(unicode) / sizeof(unicode[0]); ++i) {
            Info e;
            e.name = unicode[i];
            e.group = "Unicode";
            list.push_back(e);
        }
        for (int i = 0; i < backend_count; ++i) {
            if (std::strcmp(backends[i].group, "Unicode") != 0 || !backend_available(backends[i])) continue;
            Info e;
            e.name = backends[i].name;
            e.group = backends[i].group;
            list.push_back(e);
        }
        for (int i = 0; i < tables::single_byte_count; ++i) {
            Info e;
            e.name = tables::single_byte[i].name;
            e.group = tables::single_byte[i].group;
            list.push_back(e);
        }
        for (int i = 0; i < backend_count; ++i) {
            if (std::strcmp(backends[i].group, "Unicode") == 0 || !backend_available(backends[i])) continue;
            Info e;
            e.name = backends[i].name;
            e.group = backends[i].group;
            list.push_back(e);
        }
    }
    return list;
}

bool known(const std::string& n) {
    if (n == UTF8 || n == UTF8_BOM || n == UTF16LE || n == UTF16BE || n == UTF32LE || n == UTF32BE) return true;
    if (single_byte_table(n)) return true;
    const std::vector<Info>& l = all();
    for (size_t i = 0; i < l.size(); ++i)
        if (l[i].name == n) return true;
    return false;
}

bool valid_utf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        unsigned cp;
        const size_t n = get_utf8(s, i, cp);
        if (n == 0) return false;
        i += n;
    }
    return true;
}

std::string detect(const std::string& raw) {
    if (raw.size() >= 3 && raw.compare(0, 3, "\xEF\xBB\xBF") == 0) return UTF8_BOM;
    if (raw.size() >= 4 && raw.compare(0, 4, std::string("\xFF\xFE\x00\x00", 4)) == 0) return UTF32LE;
    if (raw.size() >= 4 && raw.compare(0, 4, std::string("\x00\x00\xFE\xFF", 4)) == 0) return UTF32BE;
    if (raw.size() >= 2 && raw.compare(0, 2, "\xFF\xFE") == 0) return UTF16LE;
    if (raw.size() >= 2 && raw.compare(0, 2, "\xFE\xFF") == 0) return UTF16BE;
    if (valid_utf8(raw)) return UTF8;
    size_t high = 0, letters = 0;   // Cyrillic in Windows-1251 is mostly high bytes; Western text has a few accents
    for (size_t i = 0; i < raw.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(raw[i]);
        if (ch >= 0xC0) { ++high; ++letters; }
        else if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) ++letters;
    }
    return (letters >= 4 && high * 10 >= letters * 6) ? CP1251 : CP1252;
}

std::string decode(const std::string& raw, const std::string& enc) {
    std::string out;
    if (enc == UTF16LE || enc == UTF16BE) {
        const bool le = enc == UTF16LE;
        size_t i = 0;
        if (raw.size() >= 2 && unit16(raw, 0, le) == 0xFEFF) i = 2;
        out.reserve(raw.size());
        for (; i + 1 < raw.size(); i += 2) {
            unsigned u = unit16(raw, i, le);
            if (u >= 0xD800 && u <= 0xDBFF && i + 3 < raw.size()) {
                const unsigned v = unit16(raw, i + 2, le);
                if (v >= 0xDC00 && v <= 0xDFFF) { u = 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00); i += 2; }
                else u = 0xFFFD;
            } else if (u >= 0xD800 && u <= 0xDFFF) u = 0xFFFD;
            put_utf8(out, u);
        }
        return out;
    }
    if (enc == UTF32LE || enc == UTF32BE) {
        const bool le = enc == UTF32LE;
        size_t i = 0;
        if (raw.size() >= 4 && unit32(raw, 0, le) == 0xFEFF) i = 4;
        out.reserve(raw.size() / 2);
        for (; i + 3 < raw.size(); i += 4) {
            unsigned u = unit32(raw, i, le);
            if (u > 0x10FFFF || (u >= 0xD800 && u <= 0xDFFF)) u = 0xFFFD;
            put_utf8(out, u);
        }
        return out;
    }
    if (enc == "ISO-8859-1") {
        out.reserve(raw.size() + raw.size() / 8);
        for (size_t i = 0; i < raw.size(); ++i) put_utf8(out, static_cast<unsigned char>(raw[i]));
        return out;
    }
    if (const unsigned short* table = single_byte_table(enc)) {
        out.reserve(raw.size() + raw.size() / 4);
        for (size_t i = 0; i < raw.size(); ++i) {
            const unsigned char ch = static_cast<unsigned char>(raw[i]);
            put_utf8(out, ch < 0x80 ? ch : table[ch - 0x80]);
        }
        return out;
    }
    if (const Backend* b = find_backend(enc)) {
        std::string bad;
        if (system_convert(*b, raw, true, out, bad)) return out;
        out.clear();
    }
    size_t i = 0;
    if (raw.size() >= 3 && raw.compare(0, 3, "\xEF\xBB\xBF") == 0) i = 3;   // UTF-8 (BOM dropped)
    out.reserve(raw.size());
    while (i < raw.size()) {
        unsigned cp;
        const size_t n = get_utf8(raw, i, cp);
        if (n == 0) { put_utf8(out, 0xFFFD); ++i; }
        else { out.append(raw, i, n); i += n; }
    }
    return out;
}

bool encode(const std::string& u, const std::string& enc, std::string& raw, std::string& bad) {
    raw.clear();
    bad.clear();
    if (enc == UTF16LE || enc == UTF16BE) {
        const bool le = enc == UTF16LE;
        raw.reserve(u.size() * 2 + 2);
        auto put = [&](unsigned v) {
            const char a = static_cast<char>(v & 0xFF), b = static_cast<char>((v >> 8) & 0xFF);
            if (le) { raw += a; raw += b; } else { raw += b; raw += a; }
        };
        put(0xFEFF);
        for (size_t i = 0; i < u.size();) {
            unsigned cp;
            size_t n = get_utf8(u, i, cp);
            if (n == 0) { cp = 0xFFFD; n = 1; }
            i += n;
            if (cp >= 0x10000) { cp -= 0x10000; put(0xD800 + (cp >> 10)); put(0xDC00 + (cp & 0x3FF)); }
            else put(cp);
        }
        return true;
    }
    if (enc == UTF32LE || enc == UTF32BE) {
        const bool le = enc == UTF32LE;
        raw.reserve(u.size() * 4 + 4);
        auto put = [&](unsigned v) {
            for (int k = 0; k < 4; ++k) raw += static_cast<char>((v >> (8 * (le ? k : 3 - k))) & 0xFF);
        };
        put(0xFEFF);
        for (size_t i = 0; i < u.size();) {
            unsigned cp;
            size_t n = get_utf8(u, i, cp);
            if (n == 0) { cp = 0xFFFD; n = 1; }
            i += n;
            put(cp);
        }
        return true;
    }
    const bool latin1 = enc == "ISO-8859-1";
    if (const unsigned short* table = single_byte_table(enc)) {
        raw.reserve(u.size());
        for (size_t i = 0; i < u.size();) {
            unsigned cp;
            size_t n = get_utf8(u, i, cp);
            if (n == 0) { cp = 0xFFFD; n = 1; }
            int byte = -1;
            if (cp < 0x80) byte = static_cast<int>(cp);
            else if (latin1) { if (cp <= 0xFF) byte = static_cast<int>(cp); }
            else {
                for (int k = 0; k < 128; ++k)
                    if (table[k] == cp) { byte = 0x80 + k; break; }
            }
            if (byte < 0) { bad.assign(u, i, n); raw.clear(); return false; }
            raw += static_cast<char>(byte);
            i += n;
        }
        return true;
    }
    if (const Backend* b = find_backend(enc)) return system_convert(*b, u, false, raw, bad);
    if (enc == UTF8_BOM) raw = "\xEF\xBB\xBF";
    raw += u;
    return true;
}

}  // namespace Encoding
