// CompletionPopup.h - the list that appears under the caret while typing a word: up to 8 names from
// the open files. The owner feeds it keys (Up/Down move, Tab/Enter accept, Esc closes) and repaints it
// over the editor; clicking a row accepts it.
#ifndef COMPLETION_POPUP_H
#define COMPLETION_POPUP_H

#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "ColorMath.h"
#include "DialogStyle.h"
#include "FlatLook.h"
#include "Theme.h"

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

#endif
