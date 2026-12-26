#ifndef SPLITTER_H
#define SPLITTER_H

#include <FL/Fl_Widget.H>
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

    int handle(int event) override {
        switch (event) {
            case FL_ENTER: active_ = true; fl_cursor(horizontal ? FL_CURSOR_NS : FL_CURSOR_WE); redraw(); return 1;
            case FL_LEAVE: if (Fl::pushed() != this) { active_ = false; fl_cursor(FL_CURSOR_DEFAULT); redraw(); } return 1;
            case FL_PUSH: return 1;
            case FL_DRAG: if (on_drag) on_drag(horizontal ? Fl::event_y() : Fl::event_x()); return 1;
            case FL_RELEASE:
                if (!Fl::event_inside(this)) { active_ = false; fl_cursor(FL_CURSOR_DEFAULT); }
                redraw();
                return 1;
            default: return Fl_Widget::handle(event);
        }
    }

    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        fl_color(Theme::rgb(active_ ? sc.cursor : ColorMath::blend(panel, sc.text, 0.14)));
        if (horizontal) fl_rectf(x(), y() + h() / 2, w(), active_ ? 2 : 1);
        else fl_rectf(x() + w() / 2, y(), active_ ? 2 : 1, h());
    }

private:
    bool active_;
};

#endif
