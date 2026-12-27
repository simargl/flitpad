#include "DialogStyle.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include "ColorMath.h"
#include "FlatLook.h"
#include "Theme.h"

namespace DialogStyle {

static unsigned lerp(unsigned a, unsigned b, double t) { return ColorMath::blend(a, b, t); }

void draw_button(int x, int y, int w, int h, const char* label, Kind kind, bool hot, bool down) {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    const unsigned fg = ColorMath::ensure_contrast(sc.text, panel);
    unsigned fill, text, border;
    if (kind == PRIMARY || kind == DANGER) {
        const unsigned accent = kind == DANGER ? lerp(panel, 0xE5534B, 0.95) : lerp(panel, sc.blue, 0.92);
        fill = down ? lerp(accent, 0x000000, 0.18) : (hot ? lerp(accent, 0xFFFFFF, 0.12) : accent);
        text = ColorMath::ensure_contrast(0xFFFFFF, fill, 110);
        border = fill;
    } else {
        fill = lerp(panel, sc.text, down ? 0.22 : (hot ? 0.15 : 0.07));
        text = kind == DANGER_TEXT ? ColorMath::ensure_contrast(0xE5534B, fill, 90) : fg;
        border = lerp(panel, sc.text, hot ? 0.30 : 0.20);
    }
    fl_color(Theme::rgb(border));
    FlatLook::fill_round(x, y, w, h, 6);
    fl_color(Theme::rgb(fill));
    FlatLook::fill_round(x + 1, y + 1, w - 2, h - 2, 5);
    fl_font(FL_HELVETICA, 14);
    fl_color(Theme::rgb(text));
    fl_draw(label, x, y + (down ? 1 : 0), w, h, FL_ALIGN_CENTER);   // a pressed button sits one pixel lower
}

void draw_panel(int x, int y, int w, int h) {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    for (int i = 6; i >= 1; --i) {
        fl_color(Theme::rgb(lerp(sc.bg, 0x000000, 0.10 + 0.07 * (7 - i))));
        fl_rect(x - i, y - i + 2, w + 2 * i, h + 2 * i);
    }
    fl_color(Theme::rgb(panel));
    fl_rectf(x, y, w, h);
    fl_color(Theme::rgb(lerp(panel, sc.text, 0.24)));
    fl_rect(x, y, w, h);
}

}  // namespace DialogStyle
