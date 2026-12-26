// FontPick.h - choosing fonts by family name (no FLTK, so it can be tested on its own).
//
// Flitpad draws with FLTK's four stock families (Courier for the editor, Helvetica for the
// interface). On Linux (Xft) those are fontconfig's generic "mono" and "sans", i.e. whatever the
// system is set to, which is a good default. On Windows and macOS they are Courier New / Arial and
// Courier / Helvetica, which look dated, so there Flitpad prefers a better family when one is
// installed. The user can always override it (font_name=, ui_font=, Choose Editor Font...).
#ifndef FONTPICK_H
#define FONTPICK_H

#include <string>
#include <vector>

namespace FontPick {

// "Cascadia Mono" -> "cascadiamono": lower case, letters and digits only (bytes >= 128 are kept, so
// non-Latin family names still compare). Used to compare names typed by hand with installed ones.
std::string normalize(const std::string& family);

// Installed family lists from Xft can look like "DejaVu Sans,DejaVu Sans Condensed": the first part.
std::string primary_family(const std::string& family);

// Index in `installed` of the family called `name` (compared with normalize(), whole name or its
// primary part), or -1.
int find_family(const std::vector<std::string>& installed, const std::string& name);

// The first of `prefs` that is installed. Returns its index in `installed` (and sets *picked to the
// installed spelling), or -1.
int pick_first(const std::vector<std::string>& installed, const std::vector<std::string>& prefs, std::string* picked);

// true if all advance widths are equal and positive (measured for i, M, W and '.').
bool is_monospace(const std::vector<int>& widths);

// "", "auto" and the old default "Courier" all mean: let Flitpad choose.
bool is_auto(const std::string& name);

// Preferred families on this platform, best first. Empty on Linux: the system's own choice is used.
const std::vector<std::string>& default_mono();
const std::vector<std::string>& default_ui();

}  // namespace FontPick

#endif
