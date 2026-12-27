// DialogStyle.h - how every dialog, list, menu and the file dialog look: one place for the panel and the
// buttons, so they all have the same colours, corners and hover / pressed effects.
#ifndef DIALOG_STYLE_H
#define DIALOG_STYLE_H

namespace DialogStyle {

enum Kind {
    NORMAL,       // quiet button
    PRIMARY,      // the default answer (solid accent colour)
    DANGER,       // the default answer when it destroys something (solid red)
    DANGER_TEXT   // not the default, but destructive: red text
};

// A rounded button. `hot`: the mouse is over it; `down`: it is being pressed.
void draw_button(int x, int y, int w, int h, const char* label, Kind kind, bool hot, bool down);

// The dialog's shadow, filled panel and border.
void draw_panel(int x, int y, int w, int h);

// True if the mouse pointer should be a hand over a button (all buttons use it).
inline int button_cursor_hand() { return 1; }

}  // namespace DialogStyle

#endif
