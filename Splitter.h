#ifndef SPLITTER_H
#define SPLITTER_H

#include <FL/Fl_Widget.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <functional>

#include "Theme.h"

// Thin vertical drag handle between the sidebar and the editor area. It draws a 1px
// rule (an accent line while hovered or dragged) and reports the pointer's x while
// dragging; the owner re-lays out the window.
class Splitter : public Fl_Widget {
public:
    std::function<void(int)> on_drag;   // pointer x (vertical handle) or y (horizontal handle)
    bool horizontal = false;            // a horizontal rule that is dragged up and down

    Splitter(int x, int y, int w, int h) : Fl_Widget(x, y, w, h), active_(false) { box(FL_NO_BOX); }
    ~Splitter() { Fl::remove_timeout(hover_cb, this); }

    int handle(int event) override {
        switch (event) {
            case FL_ENTER:   // the resize cursor shows at once; the highlight only after a short, steady hover
                fl_cursor(horizontal ? FL_CURSOR_NS : FL_CURSOR_WE);
                Fl::remove_timeout(hover_cb, this);
                Fl::add_timeout(HOVER_DELAY, hover_cb, this);
                return 1;
            case FL_LEAVE: Fl::remove_timeout(hover_cb, this); if (Fl::pushed() != this) { active_ = false; fl_cursor(FL_CURSOR_DEFAULT); repaint(); } return 1;
            case FL_PUSH: Fl::remove_timeout(hover_cb, this); if (!active_) { active_ = true; repaint(); } return 1;
            case FL_DRAG: if (on_drag) on_drag(horizontal ? Fl::event_y() : Fl::event_x()); return 1;
            case FL_RELEASE:
                if (!Fl::event_inside(this)) { active_ = false; fl_cursor(FL_CURSOR_DEFAULT); }
                repaint();
                return 1;
            default: return Fl_Widget::handle(event);
        }
    }

    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        fl_color(Theme::rgb(active_ ? ColorMath::blend(panel, sc.blue, 0.95) : ColorMath::blend(panel, sc.text, 0.14)));
        if (horizontal) fl_rectf(x(), y() + h() / 2, w(), active_ ? 2 : 1);
        else fl_rectf(x() + w() / 2, y(), active_ ? 2 : 1, h());
    }

private:
    bool active_;
    static constexpr double HOVER_DELAY = 0.5;
    static void hover_cb(void* d) {
        Splitter* s = static_cast<Splitter*>(d);
        if (s->visible() && Fl::belowmouse() == s && !s->active_) { s->active_ = true; s->repaint(); }
    }

    // The handle overlaps the sidebar and the tab bar, which only repaint their own damage: repaint the
    // whole strip from the window down, or the old line stays behind where nothing under it redraws.
    void repaint() {
        if (window()) window()->damage(FL_DAMAGE_ALL, x(), y(), w(), h());
        else redraw();
    }
};

#endif
