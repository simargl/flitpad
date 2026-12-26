#include "Dialogs.h"

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <functional>

#include "ColorMath.h"
#include "FlatLook.h"
#include "Theme.h"

namespace Dialogs {

namespace {

int g_open = 0;
std::vector<Fl_Widget*> g_stack;   // the open boxes, the last one on top
const int PAD = 20, TITLE_H = 48, BTN_H = 32, BTN_GAP = 8, LINE_H = 20, MIN_W = 380, MAX_W = 560;

unsigned lerp(unsigned a, unsigned b, double t) { return ColorMath::blend(a, b, t); }

// Splits text into lines no wider than `width` pixels (at the current font); explicit newlines stay,
// and a word longer than the line (a long path) is cut.
std::vector<std::string> wrap(const std::string& text, int width) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= text.size()) {
        size_t nl = text.find('\n', start);
        const std::string para = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        std::string line;
        size_t i = 0;
        while (i <= para.size()) {
            size_t sp = para.find(' ', i);
            std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
            while (!word.empty() && fl_width(word.c_str()) > width) {   // cut an over-long word
                size_t n = word.size();
                while (n > 1 && fl_width(word.substr(0, n).c_str()) > width) --n;
                if (!line.empty()) { lines.push_back(line); line.clear(); }
                lines.push_back(word.substr(0, n));
                word.erase(0, n);
            }
            const std::string trial = line.empty() ? word : line + " " + word;
            if (!line.empty() && fl_width(trial.c_str()) > width) { lines.push_back(line); line = word; }
            else line = trial;
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        lines.push_back(line);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return lines;
}


// A button in the dialogs' style. `selected` is the highlighted one (Enter presses it).
void draw_button(int x, int y, int w, int h, const std::string& label, bool selected, bool hot, bool danger) {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    const unsigned fg = ColorMath::ensure_contrast(sc.text, panel);
    const unsigned accent = danger ? ColorMath::blend(panel, 0xE5534B, 0.95) : ColorMath::blend(panel, sc.blue, 0.92);
    unsigned fill, text, border;
    if (selected) {
        fill = hot ? lerp(accent, 0xFFFFFF, 0.10) : accent;
        text = ColorMath::ensure_contrast(0xFFFFFF, fill, 110);
        border = fill;
    } else {
        fill = lerp(panel, sc.text, hot ? 0.14 : 0.07);
        text = danger ? ColorMath::ensure_contrast(0xE5534B, fill, 90) : fg;
        border = lerp(panel, sc.text, 0.20);
    }
    fl_color(Theme::rgb(border));
    FlatLook::fill_round(x, y, w, h, 6);
    fl_color(Theme::rgb(fill));
    FlatLook::fill_round(x + 1, y + 1, w - 2, h - 2, 5);
    fl_font(FL_HELVETICA, 14);
    fl_color(Theme::rgb(text));
    fl_draw(label.c_str(), x, y, w, h, FL_ALIGN_CENTER);
}

void draw_shadow(int x, int y, int w, int h) {
    const unsigned bg = Theme::scheme().bg;
    for (int i = 6; i >= 1; --i) {
        fl_color(Theme::rgb(lerp(bg, 0x000000, 0.10 + 0.07 * (7 - i))));
        fl_rect(x - i, y - i + 2, w + 2 * i, h + 2 * i);
    }
}

// What every box, list and menu has in common: it covers the window, takes every event, and is
// finished when `done_` is set.
class Modal : public Fl_Group {
public:
    Modal() : Fl_Group(0, 0, 10, 10) { box(FL_NO_BOX); }
    bool finished() const { return done_; }
    virtual void start() = 0;
    void resize(int X, int Y, int W, int H) override { Fl_Widget::resize(X, Y, W, H); layout(); }
protected:
    bool done_ = false;
    virtual void layout() = 0;
};

class Box : public Modal {
public:
    Box(const std::string& title, const std::string& message, const std::vector<std::string>& buttons, int primary,
        int cancel, int danger, bool with_input, const std::string& initial)
        : title_(title), message_(message), buttons_(buttons), sel_(primary), cancel_(cancel),
          danger_(danger), input_(nullptr) {
        if (with_input) {
            input_ = new Fl_Input(0, 0, 10, 10);
            input_->box(FL_FLAT_BOX);
            input_->textsize(14);
            input_->textfont(FL_HELVETICA);
            input_->value(initial.c_str());
        }
        end();
        apply_theme();
    }

    int answer() const { return answer_; }
    std::string text() const { return input_ ? input_->value() : std::string(); }

    void start() override {
        layout();
        if (input_) { input_->take_focus(); input_->position(static_cast<int>(std::string(input_->value()).size()), 0); }
        else Fl::focus(this);
        redraw();
    }

    int handle(int event) override {
        switch (event) {
            case FL_ENTER:
            case FL_MOVE: {
                const int b = button_at(Fl::event_x(), Fl::event_y());
                if (b != hover_) { hover_ = b; redraw(); }
                return 1;
            }
            case FL_LEAVE:
                hover_ = -1; redraw();
                return 1;
            case FL_PUSH:
                if (Fl_Group::handle(event)) return 1;   // the text field
                pressed_ = button_at(Fl::event_x(), Fl::event_y());
                redraw();
                return 1;
            case FL_DRAG:
                return Fl::pushed() == this ? 1 : Fl_Group::handle(event);
            case FL_RELEASE:
                if (pressed_ >= 0) {
                    const int p = pressed_;
                    pressed_ = -1;
                    redraw();
                    if (button_at(Fl::event_x(), Fl::event_y()) == p) finish(p);
                    return 1;
                }
                return Fl_Group::handle(event);
            case FL_KEYBOARD: {
                const int key = Fl::event_key();
                if (key == FL_Escape) { finish(cancel_); return 1; }
                if (key == FL_Enter || key == FL_KP_Enter) { finish(sel_); return 1; }
                const int n = static_cast<int>(buttons_.size());
                if (!input_ && (key == FL_Left || key == FL_Right || key == FL_Tab)) {
                    const bool back = key == FL_Left || (key == FL_Tab && (Fl::event_state() & FL_SHIFT));
                    sel_ = (sel_ + (back ? n - 1 : 1)) % n;
                    redraw();
                    return 1;
                }
                if (input_) Fl_Group::handle(event);
                return 1;   // nothing reaches the editor behind the box
            }
            case FL_SHORTCUT:
                return 1;
            case FL_MOUSEWHEEL:
                return 1;
            default:
                return Fl_Group::handle(event);
        }
    }

protected:
    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        const unsigned fg = ColorMath::ensure_contrast(sc.text, panel);
        const unsigned dim = ColorMath::ensure_contrast(lerp(panel, sc.text, Theme::muted(0.78)), panel, 70);

        draw_shadow(dlg_x_, dlg_y_, dlg_w_, dlg_h_);
        fl_color(Theme::rgb(panel));
        fl_rectf(dlg_x_, dlg_y_, dlg_w_, dlg_h_);
        fl_color(Theme::rgb(lerp(panel, sc.text, 0.24)));
        fl_rect(dlg_x_, dlg_y_, dlg_w_, dlg_h_);

        fl_font(FL_HELVETICA_BOLD, 15);
        fl_color(Theme::rgb(fg));
        fl_draw(title_.c_str(), dlg_x_ + PAD, dlg_y_, dlg_w_ - 2 * PAD, TITLE_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

        fl_font(FL_HELVETICA, 14);
        fl_color(Theme::rgb(input_ ? dim : fg));
        int ty = dlg_y_ + TITLE_H - 6;
        for (size_t i = 0; i < lines_.size(); ++i, ty += LINE_H)
            fl_draw(lines_[i].c_str(), dlg_x_ + PAD, ty, dlg_w_ - 2 * PAD, LINE_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

        if (input_) {   // a quiet frame around the text field
            fl_color(Theme::rgb(lerp(panel, sc.text, 0.22)));
            fl_rect(input_->x() - 1, input_->y() - 1, input_->w() + 2, input_->h() + 2);
        }
        draw_children();

        for (size_t i = 0; i < buttons_.size(); ++i) {
            const int idx = static_cast<int>(i);
            draw_button(bx_[i], by_, bw_[i], BTN_H, buttons_[i], idx == sel_, idx == hover_, idx == danger_);
        }
    }

private:
    std::string title_, message_;
    std::vector<std::string> buttons_;
    int sel_, cancel_, danger_;
    Fl_Input* input_;
    int answer_ = -1;
    int hover_ = -1, pressed_ = -1;
    int dlg_x_ = 0, dlg_y_ = 0, dlg_w_ = 0, dlg_h_ = 0, by_ = 0;
    std::vector<int> bx_, bw_;
    std::vector<std::string> lines_;

    void apply_theme() {
        if (!input_) return;
        const ColorSchemes::Scheme& sc = Theme::scheme();
        input_->color(Theme::rgb(lerp(Theme::panel_hex(), sc.bg, 0.55)));
        input_->textcolor(Theme::rgb(sc.text));
        input_->cursor_color(Theme::rgb(sc.cursor));
        input_->selection_color(Theme::selection());
    }

    void finish(int index) { answer_ = index; done_ = true; }

    int button_at(int px, int py) const {
        if (py < by_ || py >= by_ + BTN_H) return -1;
        for (size_t i = 0; i < bx_.size(); ++i)
            if (px >= bx_[i] && px < bx_[i] + bw_[i]) return static_cast<int>(i);
        return -1;
    }

    void layout() override {
        fl_font(FL_HELVETICA, 14);
        int buttons_w = 0;
        bw_.clear();
        for (size_t i = 0; i < buttons_.size(); ++i) {
            bw_.push_back(std::max(84, static_cast<int>(fl_width(buttons_[i].c_str())) + 32));
            buttons_w += bw_.back() + (i ? BTN_GAP : 0);
        }
        dlg_w_ = std::max(MIN_W, std::min(MAX_W, buttons_w + 2 * PAD));
        dlg_w_ = std::min(dlg_w_, std::max(240, w() - 40));
        lines_ = wrap(message_, dlg_w_ - 2 * PAD);
        const int input_h = input_ ? 36 : 0;
        dlg_h_ = TITLE_H - 6 + static_cast<int>(lines_.size()) * LINE_H + (input_ ? 8 + input_h : 0) + 18 + BTN_H + PAD;
        dlg_x_ = x() + (w() - dlg_w_) / 2;
        dlg_y_ = y() + std::max(20, (h() - dlg_h_) / 3);
        if (input_) input_->resize(dlg_x_ + PAD, dlg_y_ + TITLE_H - 6 + static_cast<int>(lines_.size()) * LINE_H + 8, dlg_w_ - 2 * PAD, input_h - 6);
        by_ = dlg_y_ + dlg_h_ - PAD - BTN_H;
        bx_.assign(buttons_.size(), 0);
        int bx = dlg_x_ + dlg_w_ - PAD - buttons_w;   // right aligned
        for (size_t i = 0; i < buttons_.size(); ++i) { bx_[i] = bx; bx += bw_[i] + BTN_GAP; }
    }
};


// A list to pick from, with OK / Cancel. Moving the selection reports it right away (a live preview).
class ListPick : public Modal {
public:
    ListPick(const std::string& title, const std::vector<MenuItem>& items, int initial, const std::function<void(int)>& on_change,
             const std::string& ok_label)
        : title_(title), items_(items), sel_(std::max(0, std::min(initial, static_cast<int>(items.size()) - 1))),
          on_change_(on_change), ok_label_(ok_label) {}

    int answer() const { return accepted_ ? sel_ : -1; }
    void start() override { layout(); Fl::focus(this); ensure_visible(); redraw(); }

    int handle(int event) override {
        switch (event) {
            case FL_ENTER:
            case FL_MOVE: {
                const int r = row_at(Fl::event_x(), Fl::event_y());
                if (r != hover_) { hover_ = r; redraw(); }
                return 1;
            }
            case FL_LEAVE: hover_ = -1; redraw(); return 1;
            case FL_PUSH: {
                const int ex = Fl::event_x(), ey = Fl::event_y();
                pressed_btn_ = button_at(ex, ey);
                const int r = row_at(ex, ey);
                if (r >= 0) {
                    select(r);
                    if (Fl::event_clicks() > 0) { accepted_ = true; done_ = true; }
                }
                redraw();
                return 1;
            }
            case FL_DRAG: return 1;
            case FL_RELEASE:
                if (pressed_btn_ >= 0) {
                    const int b = pressed_btn_;
                    pressed_btn_ = -1;
                    if (button_at(Fl::event_x(), Fl::event_y()) == b) { accepted_ = b == 1; done_ = true; }
                }
                return 1;
            case FL_MOUSEWHEEL:
                scroll_ = std::max(0, std::min(scroll_ + Fl::event_dy(), std::max(0, static_cast<int>(items_.size()) - visible_)));
                redraw();
                return 1;
            case FL_KEYBOARD: {
                const int key = Fl::event_key(), n = static_cast<int>(items_.size());
                if (key == FL_Escape) { done_ = true; return 1; }
                if (key == FL_Enter || key == FL_KP_Enter) { accepted_ = true; done_ = true; return 1; }
                if (key == FL_Up) select(std::max(0, sel_ - 1));
                else if (key == FL_Down) select(std::min(n - 1, sel_ + 1));
                else if (key == FL_Home) select(0);
                else if (key == FL_End) select(n - 1);
                else if (key == FL_Page_Up) select(std::max(0, sel_ - visible_));
                else if (key == FL_Page_Down) select(std::min(n - 1, sel_ + visible_));
                return 1;
            }
            case FL_SHORTCUT: return 1;
            default: return Fl_Group::handle(event);
        }
    }

protected:
    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        const unsigned fg = ColorMath::ensure_contrast(sc.text, panel);
        const unsigned dim = ColorMath::ensure_contrast(lerp(panel, sc.text, Theme::muted(0.70)), panel, 70);
        draw_shadow(dx_, dy_, dw_, dh_);
        fl_color(Theme::rgb(panel));
        fl_rectf(dx_, dy_, dw_, dh_);
        fl_color(Theme::rgb(lerp(panel, sc.text, 0.24)));
        fl_rect(dx_, dy_, dw_, dh_);
        fl_font(FL_HELVETICA_BOLD, 15);
        fl_color(Theme::rgb(fg));
        fl_draw(title_.c_str(), dx_ + PAD, dy_, dw_ - 2 * PAD, TITLE_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

        fl_push_clip(dx_, list_y_, dw_, visible_ * ROW_H);
        for (int i = 0; i < visible_; ++i) {
            const int idx = scroll_ + i;
            if (idx >= static_cast<int>(items_.size())) break;
            const int ry = list_y_ + i * ROW_H;
            const bool on = idx == sel_, hot = idx == hover_;
            if (on || hot) {
                fl_color(Theme::rgb(lerp(panel, sc.text, on ? 0.16 : 0.08)));
                FlatLook::fill_round(dx_ + 8, ry + 1, dw_ - 16, ROW_H - 2, 7);
            }
            fl_font(FL_HELVETICA, 14);
            fl_color(Theme::rgb(fg));
            fl_draw(items_[static_cast<size_t>(idx)].label.c_str(), dx_ + 22, ry, dw_ - 44 - 60, ROW_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
            fl_font(FL_HELVETICA, 12);
            fl_color(Theme::rgb(dim));
            fl_draw(items_[static_cast<size_t>(idx)].shortcut.c_str(), dx_ + dw_ - 22 - 60, ry, 60, ROW_H, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
        }
        fl_pop_clip();
        draw_button(cancel_x_, btn_y_, BW, BTN_H, "Cancel", false, hover_btn_ == 0, false);
        draw_button(ok_x_, btn_y_, BW, BTN_H, ok_label_, true, hover_btn_ == 1, false);
    }

private:
    static const int ROW_H = 30, BW = 90;
    std::string title_;
    std::vector<MenuItem> items_;
    int sel_;
    std::function<void(int)> on_change_;
    std::string ok_label_;
    bool accepted_ = false;
    int hover_ = -1, hover_btn_ = -1, pressed_btn_ = -1, scroll_ = 0, visible_ = 1;
    int dx_ = 0, dy_ = 0, dw_ = 0, dh_ = 0, list_y_ = 0, btn_y_ = 0, cancel_x_ = 0, ok_x_ = 0;

    void select(int i) {
        if (i == sel_) return;
        sel_ = i;
        ensure_visible();
        if (on_change_) on_change_(sel_);
        redraw();
    }
    void ensure_visible() {
        if (sel_ < scroll_) scroll_ = sel_;
        if (sel_ >= scroll_ + visible_) scroll_ = sel_ - visible_ + 1;
    }
    int row_at(int px, int py) const {
        if (px < dx_ || px >= dx_ + dw_ || py < list_y_ || py >= list_y_ + visible_ * ROW_H) return -1;
        const int idx = scroll_ + (py - list_y_) / ROW_H;
        return idx < static_cast<int>(items_.size()) ? idx : -1;
    }
    int button_at(int px, int py) const {
        if (py < btn_y_ || py >= btn_y_ + BTN_H) return -1;
        if (px >= cancel_x_ && px < cancel_x_ + BW) return 0;
        if (px >= ok_x_ && px < ok_x_ + BW) return 1;
        return -1;
    }
    void layout() override {
        dw_ = std::min(380, std::max(260, w() - 40));
        const int max_rows = std::max(3, (h() - 40 - TITLE_H - 2 * PAD - BTN_H - 16) / ROW_H);
        visible_ = std::max(1, std::min(static_cast<int>(items_.size()), std::min(10, max_rows)));
        dh_ = TITLE_H + visible_ * ROW_H + 16 + BTN_H + PAD + 4;
        dx_ = x() + (w() - dw_) / 2;
        dy_ = y() + std::max(20, (h() - dh_) / 3);
        list_y_ = dy_ + TITLE_H;
        btn_y_ = dy_ + dh_ - PAD - BTN_H;
        ok_x_ = dx_ + dw_ - PAD - BW;
        cancel_x_ = ok_x_ - BTN_GAP - BW;
        ensure_visible();
    }
};

// A popup menu at a point: rows with an optional shortcut text on the right, dividers, greyed items.
class PopupMenu : public Modal {
public:
    PopupMenu(int px, int py, const std::vector<MenuItem>& items) : px_(px), py_(py), items_(items) {}
    int answer() const { return answer_; }
    void start() override { layout(); Fl::focus(this); redraw(); }

    int handle(int event) override {
        switch (event) {
            case FL_ENTER:
            case FL_MOVE: {
                const int r = row_at(Fl::event_x(), Fl::event_y());
                if (r != sel_ && (r < 0 || items_[static_cast<size_t>(r)].enabled)) { sel_ = r; redraw(); }
                return 1;
            }
            case FL_PUSH:
                if (!inside(Fl::event_x(), Fl::event_y())) { done_ = true; return 1; }   // a click elsewhere closes it
                return 1;
            case FL_RELEASE: {
                const int r = row_at(Fl::event_x(), Fl::event_y());
                if (r >= 0 && items_[static_cast<size_t>(r)].enabled) { answer_ = r; done_ = true; }
                return 1;
            }
            case FL_DRAG: return 1;
            case FL_MOUSEWHEEL: return 1;
            case FL_KEYBOARD: {
                const int key = Fl::event_key();
                if (key == FL_Escape) { done_ = true; return 1; }
                if (key == FL_Enter || key == FL_KP_Enter) {
                    if (sel_ >= 0) { answer_ = sel_; done_ = true; }
                    return 1;
                }
                if (key == FL_Down || key == FL_Up || key == FL_Tab) { step(key == FL_Up ? -1 : 1); return 1; }
                if (key == FL_Home) { sel_ = -1; step(1); return 1; }
                if (key == FL_End) { sel_ = static_cast<int>(items_.size()); step(-1); return 1; }
                return 1;
            }
            case FL_SHORTCUT: return 1;
            default: return Fl_Group::handle(event);
        }
    }

protected:
    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        const unsigned fg = ColorMath::ensure_contrast(sc.text, panel);
        const unsigned dim = ColorMath::ensure_contrast(lerp(panel, sc.text, Theme::muted(0.55)), panel, 60);
        draw_shadow(mx_, my_, mw_, mh_);
        fl_color(Theme::rgb(panel));
        fl_rectf(mx_, my_, mw_, mh_);
        fl_color(Theme::rgb(lerp(panel, sc.text, 0.24)));
        fl_rect(mx_, my_, mw_, mh_);
        int y = my_ + 6;
        for (size_t i = 0; i < items_.size(); ++i) {
            const MenuItem& it = items_[i];
            const int idx = static_cast<int>(i);
            if (idx == sel_ && it.enabled) {
                fl_color(Theme::rgb(lerp(panel, sc.text, 0.16)));
                FlatLook::fill_round(mx_ + 5, y, mw_ - 10, ITEM_H, 6);
            }
            fl_font(FL_HELVETICA, 14);
            fl_color(Theme::rgb(it.enabled ? fg : dim));
            fl_draw(it.label.c_str(), mx_ + 16, y, mw_ - 32, ITEM_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
            if (!it.shortcut.empty()) {
                fl_font(FL_HELVETICA, 12);
                fl_color(Theme::rgb(dim));
                fl_draw(it.shortcut.c_str(), mx_ + 16, y, mw_ - 32, ITEM_H, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
            }
            y += ITEM_H;
            if (it.divider_after && i + 1 < items_.size()) {
                fl_color(Theme::rgb(lerp(panel, sc.text, 0.14)));
                fl_rectf(mx_ + 10, y + 3, mw_ - 20, 1);
                y += DIV_H;
            }
        }
    }

private:
    static const int ITEM_H = 28, DIV_H = 7;
    int px_, py_;
    std::vector<MenuItem> items_;
    int sel_ = -1, answer_ = -1;
    int mx_ = 0, my_ = 0, mw_ = 0, mh_ = 0;

    bool inside(int ex, int ey) const { return ex >= mx_ && ex < mx_ + mw_ && ey >= my_ && ey < my_ + mh_; }
    int row_at(int ex, int ey) const {
        if (!inside(ex, ey)) return -1;
        int y = my_ + 6;
        for (size_t i = 0; i < items_.size(); ++i) {
            if (ey >= y && ey < y + ITEM_H) return static_cast<int>(i);
            y += ITEM_H + (items_[i].divider_after && i + 1 < items_.size() ? DIV_H : 0);
        }
        return -1;
    }
    void step(int dir) {
        const int n = static_cast<int>(items_.size());
        int i = sel_;
        for (int k = 0; k < n; ++k) {
            i = (i + dir + n) % n;
            if (items_[static_cast<size_t>(i)].enabled) { sel_ = i; break; }
        }
        redraw();
    }
    void layout() override {
        fl_font(FL_HELVETICA, 14);
        int label_w = 0, key_w = 0, height = 12;
        for (size_t i = 0; i < items_.size(); ++i) {
            label_w = std::max(label_w, static_cast<int>(fl_width(items_[i].label.c_str())));
            fl_font(FL_HELVETICA, 12);
            key_w = std::max(key_w, static_cast<int>(fl_width(items_[i].shortcut.c_str())));
            fl_font(FL_HELVETICA, 14);
            height += ITEM_H + (items_[i].divider_after && i + 1 < items_.size() ? DIV_H : 0);
        }
        mw_ = std::max(180, label_w + (key_w ? key_w + 40 : 0) + 32);
        mw_ = std::min(mw_, std::max(120, w() - 8));
        mh_ = std::min(height, std::max(60, h() - 8));
        mx_ = std::max(x() + 4, std::min(px_, x() + w() - mw_ - 4));
        my_ = std::max(y() + 4, std::min(py_, y() + h() - mh_ - 4));
    }
};

// Shows the modal over `parent` until it is finished; `collect` reads the result before the widget is deleted.
void run_modal(Fl_Window* parent, Modal* box, const std::function<void()>& collect) {
    if (!parent) parent = Fl::first_window();
    if (!parent) { delete box; return; }
    ++g_open;
    g_stack.push_back(box);
    Fl_Widget* previous_focus = Fl::focus();
    Fl_Group::current(nullptr);
    parent->add(box);
    box->resize(0, 0, parent->w(), parent->h());
    box->start();
    parent->redraw();
    while (!box->finished() && parent->shown()) {
        Fl::wait();
        if (box->w() != parent->w() || box->h() != parent->h()) box->resize(0, 0, parent->w(), parent->h());
    }
    if (collect) collect();
    parent->cursor(FL_CURSOR_DEFAULT);
    parent->remove(box);
    g_stack.pop_back();
    delete box;
    parent->redraw();
    --g_open;
    if (previous_focus && previous_focus->window() == parent) previous_focus->take_focus();
}

}  // namespace

bool active() { return g_open > 0; }

Fl_Widget* top() { return g_stack.empty() ? nullptr : g_stack.back(); }

int choice(Fl_Window* parent, const std::string& title, const std::string& message,
           const std::vector<std::string>& buttons, int primary, int cancel, int danger) {
    if (buttons.empty()) return -1;
    Box* box = new Box(title, message, buttons, std::max(0, std::min(primary, static_cast<int>(buttons.size()) - 1)), cancel, danger, false, "");
    int r = -1;
    run_modal(parent, box, [&]() { r = box->answer(); });
    return r < 0 ? cancel : r;   // the window went away while the box was open
}

void alert(Fl_Window* parent, const std::string& message, const std::string& title) {
    choice(parent, title, message, std::vector<std::string>(1, "OK"), 0, 0);
}

bool input(Fl_Window* parent, const std::string& title, const std::string& prompt, const std::string& initial,
           std::string& result, const std::string& ok_label) {
    std::vector<std::string> buttons;
    buttons.push_back("Cancel");
    buttons.push_back(ok_label);
    Box* box = new Box(title, prompt, buttons, 1, 0, -1, true, initial);
    int r = -1;
    std::string text;
    run_modal(parent, box, [&]() { r = box->answer(); text = box->text(); });
    if (r != 1) return false;
    result = text;
    return true;
}

int pick(Fl_Window* parent, const std::string& title, const std::vector<MenuItem>& items, int initial,
         const std::function<void(int)>& on_change, const std::string& ok_label) {
    if (items.empty()) return -1;
    ListPick* list = new ListPick(title, items, initial, on_change, ok_label);
    int r = -1;
    run_modal(parent, list, [&]() { r = list->answer(); });
    return r;
}

int menu(Fl_Window* parent, int x, int y, const std::vector<MenuItem>& items) {
    if (items.empty()) return -1;
    PopupMenu* m = new PopupMenu(x, y, items);
    int r = -1;
    run_modal(parent, m, [&]() { r = m->answer(); });
    return r;
}

}  // namespace Dialogs
