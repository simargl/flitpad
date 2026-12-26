#include "FlatLook.h"
#include "Theme.h"

#include <algorithm>

namespace FlatLook {

namespace {

Fl_Color edge_of(Fl_Color c, float amount) { return fl_color_average(c, FL_FOREGROUND_COLOR, 1.0f - amount); }

// Filled rectangle with the four corner pixels left out: a cheap 1px radius that needs
// no knowledge of the background behind it.
void chamfered(int x, int y, int w, int h, Fl_Color fill, Fl_Color edge) {
    if (w < 3 || h < 3) { fl_color(fill); fl_rectf(x, y, w, h); return; }
    fl_color(fill);
    fl_rectf(x + 1, y + 1, w - 2, h - 2);
    fl_color(edge);
    fl_xyline(x + 1, y, x + w - 2);
    fl_xyline(x + 1, y + h - 1, x + w - 2);
    fl_yxline(x, y + 1, y + h - 2);
    fl_yxline(x + w - 1, y + 1, y + h - 2);
}

void up_box(int x, int y, int w, int h, Fl_Color c) { chamfered(x, y, w, h, c, edge_of(c, 0.22f)); }
void down_box(int x, int y, int w, int h, Fl_Color c) { chamfered(x, y, w, h, c, edge_of(c, 0.30f)); }
void thin_up_box(int x, int y, int w, int h, Fl_Color c) { chamfered(x, y, w, h, c, edge_of(c, 0.16f)); }
void thin_down_box(int x, int y, int w, int h, Fl_Color c) { chamfered(x, y, w, h, c, edge_of(c, 0.22f)); }

void frame(int x, int y, int w, int h, Fl_Color c) {
    fl_color(edge_of(c, 0.25f));
    fl_rect(x, y, w, h);
}

}  // namespace

void install() {
    Fl::set_boxtype(FL_UP_BOX, up_box, 1, 1, 2, 2);
    Fl::set_boxtype(FL_DOWN_BOX, down_box, 1, 1, 2, 2);
    Fl::set_boxtype(FL_THIN_UP_BOX, thin_up_box, 1, 1, 2, 2);
    Fl::set_boxtype(FL_THIN_DOWN_BOX, thin_down_box, 1, 1, 2, 2);
    Fl::set_boxtype(FL_UP_FRAME, frame, 1, 1, 2, 2);
    Fl::set_boxtype(FL_DOWN_FRAME, frame, 1, 1, 2, 2);
    Fl::set_boxtype(FL_THIN_UP_FRAME, frame, 1, 1, 2, 2);
    Fl::set_boxtype(FL_THIN_DOWN_FRAME, frame, 1, 1, 2, 2);
}

// ---------------------------------------------------------------------------

int SlimScrollbar::handle(int event) {
    if (event == FL_ENTER) { hover_ = true; redraw(); }
    else if (event == FL_LEAVE) { hover_ = false; redraw(); }
    return Fl_Scrollbar::handle(event);
}

void draw_icon(Icon kind, int x, int y, unsigned rgb) {
    fl_color(Theme::rgb(rgb));
    fl_line_style(FL_SOLID, 1);
    if (kind == ICON_FOLDER) {
        fl_begin_loop();
        fl_vertex(x + 1, y + 3); fl_vertex(x + 6, y + 3); fl_vertex(x + 8, y + 5); fl_vertex(x + 14, y + 5);
        fl_vertex(x + 14, y + 13); fl_vertex(x + 1, y + 13);
        fl_end_loop();
    } else if (kind == ICON_FILE) {
        fl_begin_loop();
        fl_vertex(x + 3, y + 1); fl_vertex(x + 9, y + 1); fl_vertex(x + 13, y + 5); fl_vertex(x + 13, y + 14); fl_vertex(x + 3, y + 14);
        fl_end_loop();
        fl_line(x + 9, y + 1, x + 9, y + 5);
        fl_line(x + 9, y + 5, x + 13, y + 5);
    } else {
        fl_line(x + 8, y + 3, x + 8, y + 13);
        fl_line(x + 4, y + 7, x + 8, y + 3);
        fl_line(x + 12, y + 7, x + 8, y + 3);
    }
    fl_line_style(0);
}

void fill_round(int x, int y, int w, int h, int r) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w, h) / 2);
    if (r <= 0) { fl_rectf(x, y, w, h); return; }
    const int d = 2 * r;
    fl_rectf(x + r, y, w - d, h);
    fl_rectf(x, y + r, r, h - d);
    fl_rectf(x + w - r, y + r, r, h - d);
    fl_pie(x, y, d, d, 90, 180);
    fl_pie(x + w - d, y, d, d, 0, 90);
    fl_pie(x, y + h - d, d, d, 180, 270);
    fl_pie(x + w - d, y + h - d, d, d, 270, 360);
}

void draw_slim(const Fl_Scrollbar& sb, bool hover, bool active, long track) {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    fl_color(Theme::rgb(track >= 0 ? static_cast<unsigned>(track) : sc.bg));
    fl_rectf(sb.x(), sb.y(), sb.w(), sb.h());

    const bool vertical = (sb.type() & FL_HORIZONTAL) == 0;
    const int thick = vertical ? sb.w() : sb.h();
    const int length = vertical ? sb.h() : sb.w();
    // the same track Fl_Scrollbar hit-tests: the arrow-button zones at both ends stay empty
    const int ends = (length >= 3 * thick) ? thick : 0;
    const int track_len = length - 2 * ends;
    if (track_len < 4) return;

    const double range = sb.maximum() - sb.minimum();
    int thumb_len = static_cast<int>(sb.slider_size() * track_len + 0.5);
    thumb_len = std::max(thumb_len, thick / 2 + 1);           // FLTK's own minimum: keeps dragging exact
    thumb_len = std::min(thumb_len, track_len);
    double frac = range != 0 ? (sb.value() - sb.minimum()) / range : 0.0;
    frac = std::min(1.0, std::max(0.0, frac));
    const int off = ends + static_cast<int>(frac * (track_len - thumb_len) + 0.5);

    const double strength = active ? 0.55 : (hover ? 0.42 : 0.26);
    fl_color(Theme::rgb(ColorMath::blend(track >= 0 ? static_cast<unsigned>(track) : sc.bg, sc.text, strength)));

    const int pad = 2;
    if (vertical) chamfered(sb.x() + pad, sb.y() + off, thick - 2 * pad, thumb_len, fl_color(), fl_color());
    else chamfered(sb.x() + off, sb.y() + pad, thumb_len, thick - 2 * pad, fl_color(), fl_color());
}

void SlimScrollbar::draw() { draw_slim(*this, hover_, Fl::pushed() == this); }

}  // namespace FlatLook
