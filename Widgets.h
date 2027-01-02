// Widgets.h - the small custom widgets: Splitter, StatusBar, TabSwitcher, CompletionPopup, CustomTabs.
#ifndef WIDGETS_H
#define WIDGETS_H

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Widget.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "ColorMath.h"
#include "DialogStyle.h"
#include "FlatLook.h"
#include "Theme.h"

// ---- Splitter ----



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


// ---- StatusBar ----



// Bottom bar: a message / file path on the left, and clickable segments on the right
// (position, selection, encoding, line ending, language). The owner decides what a
// click on a segment does.
class StatusBar : public Fl_Widget {
public:
    enum { SEG_NONE = 0, SEG_POS, SEG_SEL, SEG_ENC, SEG_EOL, SEG_LANG };

    struct Segment {
        int id;
        std::string text;
        bool clickable;
    };

    std::function<void(int)> on_click;

    StatusBar(int x, int y, int w, int h) : Fl_Widget(x, y, w, h), hover_(-1) { box(FL_NO_BOX); }

    void set_left(const std::string& s) {
        if (s == left_) return;
        left_ = s;
        redraw();
    }

    void set_segments(const std::vector<Segment>& v) {
        bool same = v.size() == segs_.size();
        for (size_t i = 0; same && i < v.size(); ++i) same = v[i].id == segs_[i].id && v[i].text == segs_[i].text;
        if (same) return;
        segs_ = v;
        redraw();
    }

    int handle(int event) override {
        switch (event) {
            case FL_ENTER:
            case FL_MOVE: {
                const int i = segment_at(Fl::event_x());
                const bool ok = i >= 0 && segs_[static_cast<size_t>(i)].clickable;
                const int nh = ok ? i : -1;
                if (nh != hover_) { hover_ = nh; redraw(); }
                return 1;
            }
            case FL_LEAVE:
                if (hover_ != -1) { hover_ = -1; redraw(); }
                return 1;
            case FL_PUSH: {
                const int i = segment_at(Fl::event_x());
                if (i >= 0 && segs_[static_cast<size_t>(i)].clickable && on_click) {
                    const int id = segs_[static_cast<size_t>(i)].id;
                    on_click(id);
                }
                return 1;
            }
            default:
                return Fl_Widget::handle(event);
        }
    }

    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        fl_color(Theme::rgb(panel));
        fl_rectf(x(), y(), w(), h());
        fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.14)));
        fl_rectf(x(), y(), w(), 1);

        fl_font(FL_HELVETICA, 12);
        const unsigned fg = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, 0.80), panel);
        const unsigned dim = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, 0.62), panel);
        const int ty = y() + (h() + fl_height()) / 2 - fl_descent() + 1;

        // segments from the right edge inwards
        int rx = x() + w();
        rects_.assign(segs_.size(), std::pair<int, int>(0, 0));
        for (size_t k = segs_.size(); k-- > 0;) {
            const int tw = static_cast<int>(fl_width(segs_[k].text.c_str()));
            const int sw = tw + 2 * PAD;
            rx -= sw;
            rects_[k] = std::pair<int, int>(rx, sw);
            if (static_cast<int>(k) == hover_) {
                fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.12)));
                fl_rectf(rx, y() + 1, sw, h() - 1);
            }
            fl_color(Theme::rgb(static_cast<int>(k) == hover_ ? fg : (segs_[k].clickable ? fg : dim)));
            fl_draw(segs_[k].text.c_str(), rx + PAD, ty);
        }

        // left text, elided to what is left
        const int avail = rx - x() - 2 * PAD;
        if (avail > 20) {
            fl_push_clip(x(), y(), rx - x(), h());
            fl_color(Theme::rgb(dim));
            fl_draw(fit(left_, avail).c_str(), x() + PAD + 2, ty);
            fl_pop_clip();
        }
    }

private:
    enum { PAD = 10 };
    std::string left_;
    std::vector<Segment> segs_;
    std::vector<std::pair<int, int> > rects_;
    int hover_;

    int segment_at(int ex) const {
        for (size_t i = 0; i < rects_.size(); ++i)
            if (ex >= rects_[i].first && ex < rects_[i].first + rects_[i].second) return static_cast<int>(i);
        return -1;
    }

    // Long paths lose their start, so the file name stays visible.
    static std::string fit(const std::string& s, int max_w) {
        if (fl_width(s.c_str()) <= max_w) return s;
        std::string t = s;
        while (t.size() > 4 && fl_width(("..." + t).c_str()) > max_w) {
            t.erase(0, 1);
            while (!t.empty() && (static_cast<unsigned char>(t[0]) & 0xC0) == 0x80) t.erase(0, 1);
        }
        return "..." + t;
    }
};


// ---- TabSwitcher ----



// List of the open files (in tab order, with full paths) that
// appears in the middle of the window on Ctrl+Tab. It is a plain child widget, not a
// window, so the main window keeps keyboard focus and sees the Ctrl release.
// The owner drives it: open(), move(), selected(), close().
class TabSwitcher : public Fl_Widget {
public:
    struct Entry {
        std::string title;
        std::string path;
    };

    TabSwitcher() : Fl_Widget(0, 0, 10, 10), selected_(0), top_(0) { hide(); }

    void open(const std::vector<Entry>& entries, int selected, int window_w, int window_h) {
        entries_ = entries;
        selected_ = std::min(std::max(selected, 0), static_cast<int>(entries_.size()) - 1);
        const int rows = visible_rows();
        const int w = std::min(900, std::max(420, window_w * 6 / 10));
        const int h = rows * ROW_H + 2 * PAD;
        resize((window_w - w) / 2, (window_h - h) / 2, w, h);
        keep_selection_visible();
        show();
        redraw();
    }

    void close() {
        if (!visible()) return;
        hide();
        entries_.clear();
        if (parent()) parent()->redraw();
    }

    int selected() const { return selected_; }
    int count() const { return static_cast<int>(entries_.size()); }

    void move(int delta) {
        if (entries_.empty()) return;
        const int n = static_cast<int>(entries_.size());
        selected_ = ((selected_ + delta) % n + n) % n;     // wraps around
        keep_selection_visible();
        redraw();
    }

    void select(int row) {
        if (row < 0 || row >= count()) return;
        selected_ = row;
        redraw();
    }

    // Row under window coordinates (ex, ey), or -1.
    int row_at(int ex, int ey) const {
        if (ex < x() || ex >= x() + w() || ey < y() + PAD || ey >= y() + h() - PAD) return -1;
        const int row = top_ + (ey - y() - PAD) / ROW_H;
        return row < count() ? row : -1;
    }

    void draw() override {
        fl_color(Theme::panel_bg());
        fl_rectf(x(), y(), w(), h());
        fl_color(Theme::rgb(Theme::scheme().comment));
        fl_rect(x(), y(), w(), h());

        const int rows = visible_rows();
        for (int i = 0; i < rows; ++i) {
            const int index = top_ + i;
            if (index >= count()) break;
            const int ry = y() + PAD + i * ROW_H;
            const bool sel = (index == selected_);
            if (sel) {
                fl_color(Theme::selection());
                fl_rectf(x() + 3, ry, w() - 6, ROW_H);
            }
            const Fl_Color bg = sel ? Theme::selection() : Theme::panel_bg();
            fl_font(FL_HELVETICA_BOLD, 14);
            fl_color(fl_contrast(Theme::text_strong(), bg));
            fl_draw(entries_[index].title.c_str(), x() + 14, ry + 5, w() - 28, 18, FL_ALIGN_LEFT | FL_ALIGN_CLIP);
            fl_font(FL_HELVETICA, 12);
            fl_color(fl_contrast(Theme::text(), bg));
            const std::string path = elide_left(entries_[index].path, w() - 28);
            fl_draw(path.c_str(), x() + 14, ry + 24, w() - 28, 16, FL_ALIGN_LEFT | FL_ALIGN_CLIP);
        }
        if (count() > rows) {   // a hint that the list scrolls
            char more[48];
            std::snprintf(more, sizeof(more), "%d / %d", selected_ + 1, count());
            fl_font(FL_HELVETICA, 11);
            fl_color(fl_contrast(Theme::text(), Theme::panel_bg()));
            fl_draw(more, x(), y() + h() - PAD, w() - 8, PAD, FL_ALIGN_RIGHT | FL_ALIGN_CLIP);
        }
    }

private:
    enum { ROW_H = 44, PAD = 8, MAX_ROWS = 10 };

    std::vector<Entry> entries_;
    int selected_, top_;

    int visible_rows() const { return std::min(static_cast<int>(entries_.size()), static_cast<int>(MAX_ROWS)); }

    void keep_selection_visible() {
        const int rows = visible_rows();
        if (selected_ < top_) top_ = selected_;
        if (selected_ >= top_ + rows) top_ = selected_ - rows + 1;
        top_ = std::max(0, std::min(top_, std::max(0, count() - rows)));
    }

    // "/very/long/path/file.txt" -> ".../path/file.txt" so the file name stays visible
    static std::string elide_left(const std::string& s, int max_w) {
        if (fl_width(s.c_str()) <= max_w) return s;
        std::string t = s;
        while (t.size() > 4 && fl_width(("..." + t).c_str()) > max_w) {
            t.erase(0, 1);
            while (!t.empty() && (static_cast<unsigned char>(t[0]) & 0xC0) == 0x80) t.erase(0, 1);   // keep UTF-8 intact
        }
        return "..." + t;
    }
};


// ---- CompletionPopup ----
// CompletionPopup.h - the list that appears under the caret while typing a word: up to 8 names from
// the open files. The owner feeds it keys (Up/Down move, Tab/Enter accept, Esc closes) and repaints it
// over the editor; clicking a row accepts it.



class CompletionPopup : public Fl_Widget {
public:
    enum { ROW_H = 24, MAX_ROWS = 8 };   // (an enum: std::min/max take references, which would need a definition)
    std::function<void(const std::string&)> on_accept;

    CompletionPopup() : Fl_Widget(0, 0, 10, 10), sel_(0), top_(0), prefix_len_(0), font_(FL_HELVETICA), size_(13) { box(FL_NO_BOX); hide(); }

    void set_items(const std::vector<std::string>& items, size_t prefix_len, Fl_Font font, int size) {
        items_ = items; prefix_len_ = prefix_len; font_ = font; size_ = size;
        sel_ = 0; top_ = 0;
        fit_width();
    }
    size_t count() const { return items_.size(); }
    const std::string& selected() const { return items_[static_cast<size_t>(sel_)]; }
    void move(int delta) {
        if (items_.empty()) return;
        sel_ = std::max(0, std::min(static_cast<int>(items_.size()) - 1, sel_ + delta));
        if (sel_ < top_) top_ = sel_;
        if (sel_ >= top_ + MAX_ROWS) top_ = sel_ - MAX_ROWS + 1;
        damage(FL_DAMAGE_ALL);
    }
    int rows() const { return std::min(static_cast<int>(items_.size()), static_cast<int>(MAX_ROWS)); }
    int wanted_h() const { return rows() * ROW_H + 8; }
    // below (x, y_below) if it fits in the window, else above (y_above)
    void place(int x, int y_below, int y_above, int win_w, int win_h) {
        const int ww = w(), hh = wanted_h();
        int px = std::max(4, std::min(x, win_w - ww - 4));
        int py = y_below;
        if (py + hh > win_h - 4) py = std::max(4, y_above - hh);
        resize(px, py, ww, hh);
    }

    int handle(int event) override {
        switch (event) {
            case FL_PUSH: return 1;
            case FL_RELEASE: {
                const int row = top_ + (Fl::event_y() - y() - 4) / ROW_H;
                if (Fl::event_button() == FL_LEFT_MOUSE && row >= 0 && row < static_cast<int>(items_.size()) && on_accept) on_accept(items_[static_cast<size_t>(row)]);
                return 1;
            }
            case FL_MOVE: case FL_ENTER: {
                const int row = top_ + (Fl::event_y() - y() - 4) / ROW_H;
                if (row >= 0 && row < static_cast<int>(items_.size()) && row != sel_) { sel_ = row; damage(FL_DAMAGE_ALL); }
                if (window()) window()->cursor(FL_CURSOR_DEFAULT);
                return 1;
            }
            case FL_MOUSEWHEEL: move(Fl::event_dy() > 0 ? 1 : -1); return 1;
            default: return 0;
        }
    }

    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        DialogStyle::draw_panel(x(), y(), w(), h());
        fl_font(font_, size_);
        for (int i = 0; i < rows(); ++i) {
            const size_t idx = static_cast<size_t>(top_ + i);
            const int ry = y() + 4 + i * ROW_H;
            const bool on = static_cast<int>(idx) == sel_;
            if (on) {
                fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.15)));
                FlatLook::fill_round(x() + 4, ry, w() - 8, ROW_H, 6);
            }
            const unsigned strong = ColorMath::ensure_contrast(sc.text, panel);
            const std::string& word = items_[idx];
            const std::string head = word.substr(0, std::min(prefix_len_, word.size()));
            const int tx = x() + 12, ty = ry + (ROW_H + fl_height()) / 2 - fl_descent();
            fl_color(Theme::rgb(ColorMath::ensure_contrast(sc.blue, panel, 70)));   // what is typed already
            fl_draw(head.c_str(), tx, ty);
            fl_color(Theme::rgb(ColorMath::blend(panel, strong, on ? 1.0 : 0.85)));
            fl_draw(word.c_str() + head.size(), tx + static_cast<int>(fl_width(head.c_str())), ty);
        }
    }

private:
    std::vector<std::string> items_;
    int sel_, top_;
    size_t prefix_len_;
    Fl_Font font_;
    int size_;

    void fit_width() {
        fl_font(font_, size_);
        int ww = 120;
        for (size_t i = 0; i < items_.size() && i < 60; ++i) ww = std::max(ww, static_cast<int>(fl_width(items_[i].c_str())) + 28);
        size(std::min(ww, 420), wanted_h());
    }
};


// ---- CustomTabs ----



// Fl_Tabs with a flat, modern tab bar. The pages and their show/hide logic are Fl_Tabs's;
// the bar itself is drawn and hit-tested here:
//  * the active tab is lifted into the editor colour under an accent line, hovered tabs
//    light up, and each tab has a close button (a dot instead while it has unsaved changes)
//  * tabs shrink to fit, then the bar scrolls (mouse wheel over the bar)
//  * tabs can be dragged to reorder them; a "+" at the end opens a new file
//  * middle-click closes, right-click asks the owner for a menu
//  * a click anywhere on the bar fires the callback, so the editor gets focus back
//  * a strip of action buttons (open, save, run/stop, search) sits at the left end of the bar,
//    with a tooltip after a short hover; the owner supplies their state and what they do
class CustomTabs : public Fl_Tabs {
public:
    std::function<void(Fl_Widget*)> on_middle_click;
    std::function<void(Fl_Widget*)> on_right_click;
    std::function<void(Fl_Widget*)> on_close;          // close button; the owner defers anything that deletes tabs
    std::function<bool(Fl_Widget*)> is_modified;       // shows the "unsaved" dot
    std::function<void()> on_reordered;                // the child order changed (drag)
    std::function<void()> on_new_tab;                  // "+"

    // The action strip. The owner answers: what a button does, its state and its tooltip text.
    enum Action { ACT_OPEN, ACT_SAVE, ACT_RUN, ACT_SEARCH, ACT_COUNT };
    enum ActionState { ACT_NORMAL, ACT_DISABLED, ACT_ACTIVE };   // ACT_ACTIVE on ACT_RUN = "running": shows Stop
    std::function<void(int)> on_action;
    std::function<int(int)> action_state;
    std::function<std::string(int)> action_tip;

    // Height of the tab bar: the editors sit directly below it (see TextEditorApp::create_tab).
    static const int BAR_HEIGHT = 34;
    static const int ACT_W = 30;                       // one action button's pitch
    static int lead_w() { return 8 + ACT_COUNT * ACT_W + 6; }

    CustomTabs(int x, int y, int w, int h, const char* l = 0)
        : Fl_Tabs(x, y, w, h, l), hover_(-1), hover_close_(false), hover_plus_(false), press_close_(-1),
          drag_(-1), drag_moved_(false), scroll_(0) {}

    ~CustomTabs() { Fl::remove_timeout(tip_timeout_cb, this); }

    int handle(int event) override {
        const bool in_bar = Fl::event_inside(x(), y(), w(), BAR_HEIGHT);
        switch (event) {
            case FL_ENTER:
            case FL_MOVE:
                if (in_bar) {   // the editor below may have left its text cursor behind (it only resets it on a clean leave)
                    update_hover();
                    if (window()) window()->cursor(hover_action_ >= 0 && action_enabled(hover_action_) ? FL_CURSOR_HAND : FL_CURSOR_DEFAULT);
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
                if (press_action_ >= 0) { update_hover(); redraw_bar(); return 1; }
                if (drag_ >= 0 || press_close_ >= 0) { drag_in_bar(); return 1; }
                break;
            case FL_RELEASE:
                if (press_action_ >= 0) { release_action(); return 1; }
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

    // The tooltip floats over the editor just below the bar; the owner paints it last (TextEditorApp::draw).
    void draw_tip() {
        if (!tip_on_ || tip_.empty()) return;
        int tx, ty, tw, th;
        tip_rect(tx, ty, tw, th);
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.30)));
        FlatLook::fill_round(tx, ty, tw, th, 5);
        fl_color(Theme::rgb(panel));
        FlatLook::fill_round(tx + 1, ty + 1, tw - 2, th - 2, 4);
        fl_font(FL_HELVETICA, 12);
        fl_color(Theme::rgb(ColorMath::ensure_contrast(sc.text, panel)));
        fl_draw(tip_.c_str(), tx, ty, tw, th, FL_ALIGN_CENTER);
    }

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
    int hover_action_ = -1, press_action_ = -1;
    bool tip_on_ = false;
    std::string tip_;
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
        const int avail = w() - PLUS_W - lead_w();
        if (total > avail && n > 0) {
            const double f = static_cast<double>(avail) / total;
            total = 0;
            for (int i = 0; i < n; ++i) {
                int& v = nat[static_cast<size_t>(i)];
                v = std::max<int>(TAB_MIN, static_cast<int>(v * f));
                total += v;
            }
        }
        int cx = x() + lead_w() - scroll_;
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
        const int max_scroll = std::max(0, content_w_ + PLUS_W + lead_w() - w());
        scroll_ = std::min(std::max(scroll_, 0), max_scroll);
    }

    void ensure_active_visible() {
        compute_slots();
        Fl_Widget* v = value();
        for (int i = 0; i < children(); ++i) {
            if (child(i) != v) continue;
            const Slot& s = slots_[static_cast<size_t>(i)];
            if (s.x < x() + lead_w()) scroll_ -= (x() + lead_w() - s.x);
            else if (s.x + s.w > x() + w() - PLUS_W) scroll_ += (s.x + s.w) - (x() + w() - PLUS_W);
        }
        clamp_scroll();
        compute_slots();
    }

    int tab_at(int ex, int ey) const {
        if (ey < y() || ey >= y() + BAR_HEIGHT) return -1;
        compute_slots();
        for (size_t i = 0; i < slots_.size(); ++i)
            if (ex >= slots_[i].x && ex < slots_[i].x + slots_[i].w && ex >= x() + lead_w() && ex < x() + w() - PLUS_W) return static_cast<int>(i);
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
        const int px = slots_.empty() ? x() + lead_w() : std::min(slots_.back().x + slots_.back().w, x() + w() - PLUS_W);
        return ey >= y() && ey < y() + BAR_HEIGHT && ex >= px && ex < px + PLUS_W;
    }

    void update_hover() {
        const int h = tab_at(Fl::event_x(), Fl::event_y());
        const bool hc = h >= 0 && over_close(h, Fl::event_x(), Fl::event_y());
        const bool hp = over_plus(Fl::event_x(), Fl::event_y());
        const int ha = action_at(Fl::event_x(), Fl::event_y());
        if (ha != hover_action_) set_hover_action(ha);
        if (h != hover_ || hc != hover_close_ || hp != hover_plus_) {
            hover_ = h; hover_close_ = hc; hover_plus_ = hp;
            redraw_bar();
        }
    }

    // ---- the action strip
    int action_at(int ex, int ey) const {
        if (ey < y() || ey >= y() + BAR_HEIGHT || ex < x() + 8 || ex >= x() + 8 + ACT_COUNT * ACT_W) return -1;
        return (ex - x() - 8) / ACT_W;
    }
    bool action_enabled(int a) const { return !action_state || action_state(a) != ACT_DISABLED; }
    void action_box(int a, int& bx, int& by, int& bw, int& bh) const {
        bx = x() + 8 + a * ACT_W + 1; by = y() + 4; bw = ACT_W - 2; bh = BAR_HEIGHT - 8;
    }
    void tip_rect(int& tx, int& ty, int& tw, int& th) const {
        fl_font(FL_HELVETICA, 12);
        tw = static_cast<int>(fl_width(tip_.c_str())) + 18; th = 22;
        int bx, by, bw, bh;
        action_box(hover_action_ < 0 ? 0 : hover_action_, bx, by, bw, bh);
        tx = bx; ty = y() + BAR_HEIGHT + 4;
    }
    void hide_tip() {
        Fl::remove_timeout(tip_timeout_cb, this);
        if (!tip_on_) return;
        int tx, ty, tw, th;
        tip_rect(tx, ty, tw, th);
        tip_on_ = false;
        damage(FL_DAMAGE_ALL, tx - 2, ty - 2, tw + 4, th + 4);
    }
    void set_hover_action(int a) {
        hide_tip();
        hover_action_ = a;
        if (a >= 0 && action_tip) {
            tip_ = action_tip(a);
            if (!tip_.empty()) Fl::add_timeout(0.45, tip_timeout_cb, this);
        }
        if (window()) window()->cursor(a >= 0 && action_enabled(a) ? FL_CURSOR_HAND : FL_CURSOR_DEFAULT);
        redraw_bar();
    }
    static void tip_timeout_cb(void* d) {
        CustomTabs* t = static_cast<CustomTabs*>(d);
        if (t->hover_action_ < 0 || t->press_action_ >= 0) return;
        t->tip_ = t->action_tip ? t->action_tip(t->hover_action_) : std::string();
        if (t->tip_.empty()) return;
        t->tip_on_ = true;
        int tx, ty, tw, th;
        t->tip_rect(tx, ty, tw, th);
        t->damage(FL_DAMAGE_ALL, tx - 2, ty - 2, tw + 4, th + 4);
    }
    void release_action() {
        const int a = press_action_;
        press_action_ = -1;
        const bool fire = a == action_at(Fl::event_x(), Fl::event_y()) && action_enabled(a);
        redraw_bar();
        if (fire && on_action) on_action(a);
    }

    void clear_hover() {
        if (hover_action_ != -1) set_hover_action(-1);
        if (hover_ != -1 || hover_close_ || hover_plus_) {
            hover_ = -1; hover_close_ = false; hover_plus_ = false;
            redraw_bar();
        }
    }

    int push_in_bar() {
        const int ex = Fl::event_x(), ey = Fl::event_y();
        const int act = action_at(ex, ey);
        if (act >= 0) {
            if (Fl::event_button() == FL_LEFT_MOUSE && action_enabled(act)) { hide_tip(); press_action_ = act; redraw_bar(); }
            return 1;
        }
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

    void draw_actions(unsigned panel, const ColorSchemes::Scheme& sc) {
        for (int a = 0; a < ACT_COUNT; ++a) {
            const int st = action_state ? action_state(a) : ACT_NORMAL;
            const bool hot = a == hover_action_ && st != ACT_DISABLED;
            const bool down = a == press_action_ && hot;
            int bx, by, bw, bh;
            action_box(a, bx, by, bw, bh);
            if (hot) {
                fl_color(Theme::rgb(mix(panel, sc.text, down ? 0.22 : 0.13)));
                FlatLook::fill_round(bx, by, bw, bh, 6);
            }
            unsigned ink = st == ACT_DISABLED ? mix(panel, sc.text, 0.28) : mix(panel, sc.text, hot ? 0.95 : 0.66);
            if (a == ACT_RUN && st != ACT_DISABLED) ink = st == ACT_ACTIVE ? mix(panel, 0xE5534B, 0.95) : mix(panel, 0x3FB950, hot ? 1.0 : 0.85);
            ink = ColorMath::ensure_contrast(ink, hot ? mix(panel, sc.text, 0.13) : panel, 60);
            fl_color(Theme::rgb(ink));
            const int l = bx + bw / 2 - 8, t = by + bh / 2 - 8 + (down ? 1 : 0);   // a 16 px icon cell
            switch (a) {
                case ACT_OPEN:
                    fl_rectf(l, t + 1, 6, 3);
                    fl_rect(l, t + 3, 16, 11);
                    break;
                case ACT_SAVE:
                    fl_rect(l + 1, t + 1, 14, 14);
                    fl_rect(l + 4, t + 1, 8, 5);
                    fl_rect(l + 4, t + 9, 8, 6);
                    break;
                case ACT_RUN:
                    if (st == ACT_ACTIVE) fl_rectf(l + 3, t + 3, 10, 10);
                    else fl_polygon(l + 3, t + 1, l + 3, t + 14, l + 14, t + 7);
                    break;
                default:   // search
                    fl_line_style(FL_SOLID, 2);
                    fl_arc(l + 1, t + 1, 10, 10, 0, 360);
                    fl_line(l + 9, t + 9, l + 14, t + 14);
                    fl_line_style(0);
                    break;
            }
        }
        const unsigned rule = mix(panel, sc.text, 0.14);
        fl_color(Theme::rgb(rule));
        fl_rectf(x() + lead_w() - 4, y() + 8, 1, BAR_HEIGHT - 16);
    }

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

        fl_color(Theme::rgb(rule));
        fl_rectf(x(), y() + BAR_HEIGHT - 1, lead_w(), 1);
        draw_actions(panel, sc);

        for (int i = 0; i < children(); ++i) {
            const Slot& s = slots_[static_cast<size_t>(i)];
            if (s.x + s.w < x() + lead_w() || s.x > x() + w()) continue;
            Fl_Widget* c = child(i);
            const bool is_active = (c == active);
            const bool hot = (i == hover_) || (i == drag_);
            const bool modified = is_modified && is_modified(c);

            unsigned bg = panel;
            if (is_active) bg = sc.bg;
            else if (hot) bg = mix(panel, sc.text, 0.07);

            const int clip_r = x() + w() - PLUS_W;
            fl_push_clip(std::max(s.x, x() + lead_w()), y(), std::min(s.x + s.w, clip_r) - std::max(s.x, x() + lead_w()), BAR_HEIGHT);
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
        const int end_x = children() ? std::min(slots_.back().x + slots_.back().w, x() + w() - PLUS_W) : x() + lead_w();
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
