// Encoding.h - character encodings for files (no FLTK). The editor works in UTF-8 internally;
// these convert from and to what a file really contains.
//
// Built in: UTF-8 (with or without BOM), UTF-16 and UTF-32 (both byte orders, with BOM) and ~35
// single-byte encodings (ISO-8859-x, Windows-125x, IBM/DOS pages, KOI8, Mac). The East Asian ones
// (GB18030, GBK, Big5, Shift_JIS, EUC-JP, EUC-KR ...) and UTF-7 come from the system: iconv on
// Linux / macOS, the code page functions on Windows; all() lists only what the system has.
#ifndef ENCODING_H
#define ENCODING_H

#include <string>
#include <vector>

namespace Encoding {

// The names shown in the status bar and used by the palette commands.
extern const char* const UTF8;        // "UTF-8"
extern const char* const UTF8_BOM;    // "UTF-8 BOM"
extern const char* const UTF16LE;     // "UTF-16 LE"  (with byte order mark)
extern const char* const UTF16BE;     // "UTF-16 BE"
extern const char* const UTF32LE;     // "UTF-32 LE"
extern const char* const UTF32BE;     // "UTF-32 BE"
extern const char* const CP1252;      // "Windows-1252" (Western European)
extern const char* const CP1250;      // "Windows-1250" (Central European: Serbian / Croatian Latin, Czech, Polish ...)
extern const char* const CP1251;      // "Windows-1251" (Cyrillic: Serbian, Russian, Bulgarian ...)
extern const char* const ISO88592;    // "ISO-8859-2"   (Latin-2)
extern const char* const ISO88595;    // "ISO-8859-5"   (Cyrillic)

struct Info {
    std::string name;    // what the user sees and the palette uses
    std::string group;   // "Unicode", "Cyrillic", "East Asian" ...
};

// Every encoding this system can read and write, in menu order (Unicode first).
const std::vector<Info>& all();

bool known(const std::string& name);

// Strict check: no overlong forms, surrogates or values above U+10FFFF.
bool valid_utf8(const std::string& s);

// Looks at the raw bytes of a file: a byte order mark decides (UTF-8, UTF-16, UTF-32); otherwise
// valid UTF-8 is UTF-8, and anything else is taken to be Windows-1252 - or Windows-1251 when most
// of its letters are high bytes (which is what Cyrillic text in that encoding looks like). The other
// single-byte and the East Asian encodings can't be told from Windows-1252 by the bytes alone: the
// editor says so and the palette reopens a file as any of them.
std::string detect(const std::string& raw);

// Raw file bytes -> UTF-8 text, as `encoding` (a byte order mark is dropped). Bytes that do not
// fit the encoding become U+FFFD. Unknown names are treated as UTF-8.
std::string decode(const std::string& raw, const std::string& encoding);

// UTF-8 text -> file bytes (with the byte order mark the encoding calls for). Returns false, with
// `bad` set to the first character that can't be stored (or "?" if the system doesn't say which),
// if the text has one the encoding lacks.
bool encode(const std::string& utf8, const std::string& encoding, std::string& raw, std::string& bad);

}  // namespace Encoding

#endif
