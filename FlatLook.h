// FlatLook.h - a flat, modern replacement for FLTK's gtk+ boxes, and a slim scrollbar.
//
// install() re-defines the up/down boxes and frames (buttons, inputs, menus, check
// boxes) as flat shapes with a 1px border and cut corners; their colours still come
// from the widgets, so every colour scheme works. Call it after Fl::scheme("gtk+").
#ifndef FLAT_LOOK_H
#define FLAT_LOOK_H

#include <FL/Fl.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/fl_draw.H>

namespace FlatLook {

void install();

// Overlay-style scrollbar: no arrow buttons, a rounded thumb that brightens on hover.
// Hit-testing is Fl_Scrollbar's own, so it is only the drawing that changes.
// Paints `sb` (any Fl_Scrollbar, e.g. the ones inside Fl_Browser) in the slim style.
// `track` is the background colour behind the thumb (0xRRGGBB); the default is the editor background.
void draw_slim(const Fl_Scrollbar& sb, bool hover, bool active, long track = -1);

// 16 x 16 line icons shared by the sidebar and the open dialog, drawn in colour `rgb` (0xRRGGBB).
enum Icon { ICON_FOLDER, ICON_FILE, ICON_UP };
void draw_icon(Icon kind, int x, int y, unsigned rgb);

// Filled rounded rectangle in the current colour (corner radius r, limited to half the size).
void fill_round(int x, int y, int w, int h, int r);

class SlimScrollbar : public Fl_Scrollbar {
public:
    SlimScrollbar(int x, int y, int w, int h) : Fl_Scrollbar(x, y, w, h), hover_(false) {}

    int handle(int event) override;

protected:
    void draw() override;

private:
    bool hover_;
};

}  // namespace FlatLook

#endif
