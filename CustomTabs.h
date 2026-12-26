#ifndef CUSTOM_TABS_H
#define CUSTOM_TABS_H

#include <FL/Fl.H>
#include <FL/Fl_Tabs.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "Theme.h"

// Fl_Tabs with a flat, modern tab bar. The pages and their show/hide logic are Fl_Tabs's;
// the bar itself is drawn and hit-tested here:
//  * the active tab is lifted into the editor colour under an accent line, hovered tabs
//    light up, and each tab has a close button (a dot instead while it has unsaved changes)
//  * tabs shrink to fit, then the bar scrolls (mouse wheel over the bar)
//  * tabs can be dragged to reorder them; a "+" at the end opens a new file
//  * middle-click closes, right-click asks the owner for a menu
//  * a click anywhere on the bar fires the callback, so the editor gets focus back
class CustomTabs : public Fl_Tabs {
public:
    std::function<void(Fl_Widget*)> on_middle_click;
    std::function<void(Fl_Widget*)> on_right_click;
    std::function<void(Fl_Widget*)> on_close;          // close button; the owner defers anything that deletes tabs
    std::function<bool(Fl_Widget*)> is_modified;       // shows the "unsaved" dot
    std::function<void()> on_reordered;                // the child order changed (drag)
    std::function<void()> on_new_tab;                  // "+"

    // Height of the tab bar: the editors sit directly below it (see TextEditorApp::create_tab).
    static const int BAR_HEIGHT = 34;

    CustomTabs(int x, int y, int w, int h, const char* l = 0)
        : Fl_Tabs(x, y, w, h, l), hover_(-1), hover_close_(false), hover_plus_(false), press_close_(-1),
          drag_(-1), drag_moved_(false), scroll_(0) {}

    int handle(int event) override {
        const bool in_bar = Fl::event_inside(x(), y(), w(), BAR_HEIGHT);
        switch (event) {
            case FL_ENTER:
            case FL_MOVE:
                if (in_bar) {   // the editor below may have left its text cursor behind (it only resets it on a clean leave)
                    if (window()) window()->cursor(FL_CURSOR_DEFAULT);
                    update_hover();
                    return 1;
                }
                clear_hover();
                break;
            case FL_LEAVE:
                clear_hover();
                break;
            case FL_PUSH:
                if (in_bar) return push_in_bar();
                break;
            case FL_DRAG:
                if (drag_ >= 0 || press_close_ >= 0) { drag_in_bar(); return 1; }
                break;
            case FL_RELEASE:
                if (drag_ >= 0 || press_close_ >= 0) { release_in_bar(); return 1; }
                break;
            case FL_MOUSEWHEEL:
                if (in_bar) {
                    scroll_ += (Fl::event_dy() + Fl::event_dx()) * 40;
                    clamp_scroll();
                    redraw_bar();
                    return 1;
                }
                break;
            default:
                break;
        }
        return Fl_Tabs::handle(event);
    }

    void redraw_bar() { damage(FL_DAMAGE_SCROLL, x(), y(), w(), BAR_HEIGHT); }

protected:
    void draw() override {
        const int d = damage();
        if (d & FL_DAMAGE_ALL) {
            fl_color(Theme::window_bg());
            fl_rectf(x(), y() + BAR_HEIGHT, w(), h() - BAR_HEIGHT);
        }
        if (d & (FL_DAMAGE_ALL | FL_DAMAGE_SCROLL)) draw_bar();
        Fl_Widget* v = value();
        if (v) {
            if (d & FL_DAMAGE_ALL) draw_child(*v);
            else update_child(*v);
        }
    }

private:
    struct Slot { int x, w; };

    int hover_;
    bool hover_close_, hover_plus_;
    int press_close_;
    int drag_;
    bool drag_moved_;
    int scroll_;
    int drag_grab_dx_ = 0;
    mutable std::vector<Slot> slots_;

    enum { TAB_MIN = 76, TAB_MAX = 230, CLOSE = 16, PLUS_W = 34 };

    static std::string label_of(const Fl_Widget* c) { return c->label() ? c->label() : ""; }

    // Elide with "..." so the file's start stays readable.
    static std::string fit(const std::string& s, int max_w) {
        if (max_w <= 0) return "";
        if (fl_width(s.c_str()) <= max_w) return s;
        std::string t = s;
        while (!t.empty() && fl_width((t + "...").c_str()) > max_w) {
            t.erase(t.size() - 1);
            while (!t.empty() && (static_cast<unsigned char>(t[t.size() - 1]) & 0xC0) == 0x80) t.erase(t.size() - 1);
        }
        return t + "...";
    }

    void compute_slots() const {
        const int n = children();
        slots_.assign(static_cast<size_t>(n), Slot());
        fl_font(FL_HELVETICA, 13);
        int total = 0;
        std::vector<int> nat(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            const int tw = static_cast<int>(fl_width(label_of(child(i)).c_str()));
            nat[static_cast<size_t>(i)] = std::min<int>(TAB_MAX, std::max<int>(TAB_MIN + 14, tw + 14 + CLOSE + 16));
            total += nat[static_cast<size_t>(i)];
        }
        const int avail = w() - PLUS_W;
        if (total > avail && n > 0) {
            const double f = static_cast<double>(avail) / total;
            total = 0;
            for (int i = 0; i < n; ++i) {
                int& v = nat[static_cast<size_t>(i)];
                v = std::max<int>(TAB_MIN, static_cast<int>(v * f));
                total += v;
            }
        }
        int cx = x() - scroll_;
        for (int i = 0; i < n; ++i) {
            slots_[static_cast<size_t>(i)].x = cx;
            slots_[static_cast<size_t>(i)].w = nat[static_cast<size_t>(i)];
            cx += nat[static_cast<size_t>(i)];
        }
        content_w_ = total;
    }
    mutable int content_w_ = 0;

    void clamp_scroll() {
        compute_slots();
        const int max_scroll = std::max(0, content_w_ + PLUS_W - w());
        scroll_ = std::min(std::max(scroll_, 0), max_scroll);
    }

    void ensure_active_visible() {
        compute_slots();
        Fl_Widget* v = value();
        for (int i = 0; i < children(); ++i) {
            if (child(i) != v) continue;
            const Slot& s = slots_[static_cast<size_t>(i)];
            if (s.x < x()) scroll_ -= (x() - s.x);
            else if (s.x + s.w > x() + w() - PLUS_W) scroll_ += (s.x + s.w) - (x() + w() - PLUS_W);
        }
        clamp_scroll();
        compute_slots();
    }

    int tab_at(int ex, int ey) const {
        if (ey < y() || ey >= y() + BAR_HEIGHT) return -1;
        compute_slots();
        for (size_t i = 0; i < slots_.size(); ++i)
            if (ex >= slots_[i].x && ex < slots_[i].x + slots_[i].w && ex < x() + w() - PLUS_W) return static_cast<int>(i);
        return -1;
    }

    bool over_close(int i, int ex, int ey) const {
        if (i < 0 || i >= static_cast<int>(slots_.size())) return false;
        const Slot& s = slots_[static_cast<size_t>(i)];
        const int cx = s.x + s.w - CLOSE - 8, cy = y() + (BAR_HEIGHT - CLOSE) / 2;
        return ex >= cx - 3 && ex < cx + CLOSE + 3 && ey >= cy - 3 && ey < cy + CLOSE + 3;
    }

    bool over_plus(int ex, int ey) const {
        compute_slots();
        const int px = slots_.empty() ? x() : std::min(slots_.back().x + slots_.back().w, x() + w() - PLUS_W);
        return ey >= y() && ey < y() + BAR_HEIGHT && ex >= px && ex < px + PLUS_W;
    }

    void update_hover() {
        const int h = tab_at(Fl::event_x(), Fl::event_y());
        const bool hc = h >= 0 && over_close(h, Fl::event_x(), Fl::event_y());
        const bool hp = over_plus(Fl::event_x(), Fl::event_y());
        if (h != hover_ || hc != hover_close_ || hp != hover_plus_) {
            hover_ = h; hover_close_ = hc; hover_plus_ = hp;
            redraw_bar();
        }
    }

    void clear_hover() {
        if (hover_ != -1 || hover_close_ || hover_plus_) {
            hover_ = -1; hover_close_ = false; hover_plus_ = false;
            redraw_bar();
        }
    }

    int push_in_bar() {
        const int ex = Fl::event_x(), ey = Fl::event_y();
        const int i = tab_at(ex, ey);
        if (i < 0) {
            if (Fl::event_button() == FL_LEFT_MOUSE && over_plus(ex, ey) && on_new_tab) { on_new_tab(); }
            return 1;
        }
        Fl_Widget* tab = child(i);
        if (Fl::event_button() == FL_MIDDLE_MOUSE) { if (on_middle_click) on_middle_click(tab); return 1; }
        if (Fl::event_button() == FL_RIGHT_MOUSE) { if (on_right_click) on_right_click(tab); return 1; }
        if (Fl::event_button() != FL_LEFT_MOUSE) return 1;
        if (over_close(i, ex, ey)) { press_close_ = i; return 1; }
        if (value() != tab) value(tab);
        drag_ = i;
        drag_moved_ = false;
        drag_grab_dx_ = ex - slots_[static_cast<size_t>(i)].x;
        redraw_bar();
        return 1;
    }

    void drag_in_bar() {
        if (press_close_ >= 0) { update_hover(); return; }
        const int ex = Fl::event_x();
        compute_slots();
        const int n = children();
        // swap with a neighbour when the dragged tab's centre passes the neighbour's centre
        for (int guard = 0; guard < n && drag_ >= 0; ++guard) {
            const Slot& cur = slots_[static_cast<size_t>(drag_)];
            const int centre = ex - drag_grab_dx_ + cur.w / 2;
            if (drag_ + 1 < n && centre > slots_[static_cast<size_t>(drag_ + 1)].x + slots_[static_cast<size_t>(drag_ + 1)].w / 2) {
                insert(*child(drag_), drag_ + 2);
                ++drag_; drag_moved_ = true;
            } else if (drag_ > 0 && centre < slots_[static_cast<size_t>(drag_ - 1)].x + slots_[static_cast<size_t>(drag_ - 1)].w / 2) {
                insert(*child(drag_), drag_ - 1);
                --drag_; drag_moved_ = true;
            } else break;
            compute_slots();
        }
        update_hover();
        redraw_bar();
    }

    void release_in_bar() {
        const int ex = Fl::event_x(), ey = Fl::event_y();
        if (press_close_ >= 0) {
            const int i = press_close_;
            press_close_ = -1;
            compute_slots();
            if (i < children() && over_close(i, ex, ey) && on_close) on_close(child(i));
            update_hover();
            return;
        }
        const bool moved = drag_moved_;
        drag_ = -1;
        drag_moved_ = false;
        if (moved && on_reordered) on_reordered();
        set_changed();
        do_callback();    // the owner puts the keyboard focus back in the editor
        redraw_bar();
    }

    static unsigned mix(unsigned a, unsigned b, double t) { return ColorMath::blend(a, b, t); }

    void draw_bar() {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        ensure_active_visible();

        fl_push_clip(x(), y(), w(), BAR_HEIGHT);
        fl_color(Theme::rgb(panel));
        fl_rectf(x(), y(), w(), BAR_HEIGHT);

        Fl_Widget* active = value();
        const unsigned dim_text = ColorMath::ensure_contrast(mix(panel, sc.text, 0.62), panel);
        const unsigned rule = mix(panel, sc.text, 0.14);

        for (int i = 0; i < children(); ++i) {
            const Slot& s = slots_[static_cast<size_t>(i)];
            if (s.x + s.w < x() || s.x > x() + w()) continue;
            Fl_Widget* c = child(i);
            const bool is_active = (c == active);
            const bool hot = (i == hover_) || (i == drag_);
            const bool modified = is_modified && is_modified(c);

            unsigned bg = panel;
            if (is_active) bg = sc.bg;
            else if (hot) bg = mix(panel, sc.text, 0.07);

            const int clip_r = x() + w() - PLUS_W;
            fl_push_clip(std::max(s.x, x()), y(), std::min(s.x + s.w, clip_r) - std::max(s.x, x()), BAR_HEIGHT);
            fl_color(Theme::rgb(bg));
            fl_rectf(s.x, y(), s.w, BAR_HEIGHT);
            if (is_active) {
                fl_color(Theme::rgb(sc.cursor));
                fl_rectf(s.x, y(), s.w, 2);
            } else {
                fl_color(Theme::rgb(rule));
                fl_rectf(s.x, y() + BAR_HEIGHT - 1, s.w, 1);                      // bar's bottom rule under inactive tabs
                fl_rectf(s.x + s.w - 1, y() + 8, 1, BAR_HEIGHT - 16);              // hairline separator
            }

            // label
            fl_font(is_active ? FL_HELVETICA : FL_HELVETICA, 13);
            const int pad = 14, text_w = s.w - pad - CLOSE - 14;
            const std::string t = fit(label_of(c), text_w);
            fl_color(Theme::rgb(is_active ? ColorMath::ensure_contrast(sc.text, bg) : ColorMath::ensure_contrast(dim_text, bg)));
            fl_draw(t.c_str(), s.x + pad, y() + (BAR_HEIGHT + fl_height()) / 2 - fl_descent() + (is_active ? 0 : 1));

            // close button / modified dot
            const int cx = s.x + s.w - CLOSE - 8, cy = y() + (BAR_HEIGHT - CLOSE) / 2;
            const bool on_btn = (i == hover_ && hover_close_) || i == press_close_;
            if (hot || is_active || modified) {
                if (on_btn) {
                    fl_color(Theme::rgb(mix(bg, sc.text, 0.20)));
                    fl_rectf(cx, cy, CLOSE, CLOSE);
                    fl_color(Theme::rgb(bg));                                      // soften the corners
                    fl_point(cx, cy); fl_point(cx + CLOSE - 1, cy); fl_point(cx, cy + CLOSE - 1); fl_point(cx + CLOSE - 1, cy + CLOSE - 1);
                }
                if (modified && !hot && !on_btn) {
                    fl_color(Theme::rgb(is_active ? sc.cursor : mix(bg, sc.text, 0.55)));
                    fl_pie(cx + CLOSE / 2 - 4, cy + CLOSE / 2 - 4, 9, 9, 0, 360);
                } else if (hot || is_active) {
                    fl_color(Theme::rgb(ColorMath::ensure_contrast(on_btn ? sc.text : mix(bg, sc.text, is_active || on_btn ? 0.75 : 0.55), bg)));
                    const int o = 4, mx = cx + CLOSE / 2, my = cy + CLOSE / 2;
                    fl_line(mx - o, my - o, mx + o, my + o);
                    fl_line(mx - o, my + o, mx + o, my - o);
                }
            }
            fl_pop_clip();
        }

        // fill the rest of the bar with its bottom rule, then the "+"
        const int end_x = children() ? std::min(slots_.back().x + slots_.back().w, x() + w() - PLUS_W) : x();
        fl_color(Theme::rgb(rule));
        fl_rectf(end_x, y() + BAR_HEIGHT - 1, x() + w() - end_x, 1);
        if (end_x + PLUS_W <= x() + w()) {
            const int px = end_x + PLUS_W / 2, py = y() + BAR_HEIGHT / 2;
            if (hover_plus_) {
                fl_color(Theme::rgb(mix(panel, sc.text, 0.12)));
                fl_rectf(px - 11, py - 11, 22, 22);
            }
            fl_color(Theme::rgb(ColorMath::ensure_contrast(mix(panel, sc.text, hover_plus_ ? 0.9 : 0.6), panel)));
            fl_line(px - 5, py, px + 5, py);
            fl_line(px, py - 5, px, py + 5);
        }
        fl_pop_clip();
    }
};

#endif
