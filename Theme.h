// Theme.h - the colours the widgets use, taken from the active colour scheme.
//
// The scheme can be switched at run time (View menu); set_scheme() + apply() and
// then re-colouring the widgets is all that takes (TextEditorApp::apply_theme()).
// The scheme definitions live in ColorSchemes.cxx.
#ifndef THEME_H
#define THEME_H

#include <algorithm>
#include <FL/Fl.H>
#include "ColorMath.h"
#include "ColorSchemes.h"

namespace Theme {

inline const ColorSchemes::Scheme*& scheme_ref() {
    static const ColorSchemes::Scheme* s = ColorSchemes::fallback(true);
    return s;
}
inline const ColorSchemes::Scheme& scheme() { return *scheme_ref(); }
inline void set_scheme(const ColorSchemes::Scheme* s) { if (s) scheme_ref() = s; }

inline Fl_Color rgb(unsigned hex) {
    return fl_rgb_color(static_cast<uchar>((hex >> 16) & 0xff), static_cast<uchar>((hex >> 8) & 0xff),
                        static_cast<uchar>(hex & 0xff));
}

// Sidebar, status bar, menus and input fields sit on a darker (dark
// schemes) or a hint darker (light schemes) shade of the editor background.
inline unsigned panel_hex() { return ColorMath::blend(scheme().bg, 0x000000, scheme().dark ? 0.20 : 0.06); }
// Secondary text and icons are the text colour mixed towards the background by (1 - t). On a light scheme
// the same mix looks washed out, so there it stays closer to the full text colour.
inline double muted(double t) { return scheme().dark ? t : 0.45 + 0.55 * t; }
inline unsigned ui_text_hex() { return ColorMath::ensure_contrast(scheme().text, panel_hex()); }

inline Fl_Color window_bg()      { return rgb(scheme().bg); }
inline Fl_Color editor_bg()      { return rgb(scheme().bg); }
inline Fl_Color panel_bg()       { return rgb(panel_hex()); }
inline Fl_Color text()           { return rgb(ui_text_hex()); }               // UI labels
inline Fl_Color text_strong()    { return rgb(scheme().text); }               // editor and input text
// The gutter is the editor background with a faint tint, not a separate slab of colour,
// and the numbers stay quiet so the code is what you read.
inline unsigned gutter_hex() { return ColorMath::blend(scheme().bg, scheme().text, 0.035); }
inline Fl_Color line_number_fg() { return rgb(ColorMath::ensure_contrast(ColorMath::blend(scheme().bg, scheme().text, 0.42), gutter_hex(), 70)); }
inline Fl_Color line_number_bg() { return rgb(gutter_hex()); }
inline Fl_Color cursor()         { return rgb(scheme().cursor); }
// The colour of selected text. Schemes that only define a faint grey one (Monokai's 49483e ...)
// get a clear tint of their own blue instead, so a selection is seen at a glance.
inline unsigned selection_hex() {
    const ColorSchemes::Scheme& sc = scheme();
    const unsigned r = (sc.selection >> 16) & 0xFF, g = (sc.selection >> 8) & 0xFF, b = sc.selection & 0xFF;
    const unsigned hi = std::max(r, std::max(g, b)), lo = std::min(r, std::min(g, b));
    if (hi - lo >= 48) return sc.selection;                       // already a real colour
    return ColorMath::blend(sc.bg, sc.blue, sc.dark ? 0.52 : 0.40);
}
inline Fl_Color selection()      { return rgb(selection_hex()); }
inline Fl_Color button_bg()      { return panel_bg(); }

// Global FLTK colours: widgets that are not coloured explicitly (scrollbars,
// buttons, ...) derive theirs from these. Call again after changing the scheme.
inline void apply() {
    const unsigned bg = scheme().bg, panel = panel_hex(), fg = ui_text_hex(), sel = selection_hex();
    Fl::background(static_cast<uchar>(bg >> 16), static_cast<uchar>(bg >> 8), static_cast<uchar>(bg));
    Fl::background2(static_cast<uchar>(panel >> 16), static_cast<uchar>(panel >> 8), static_cast<uchar>(panel));
    Fl::foreground(static_cast<uchar>(fg >> 16), static_cast<uchar>(fg >> 8), static_cast<uchar>(fg));
    Fl::set_color(FL_SELECTION_COLOR, static_cast<uchar>(sel >> 16), static_cast<uchar>(sel >> 8), static_cast<uchar>(sel));
}

}  // namespace Theme

#endif
