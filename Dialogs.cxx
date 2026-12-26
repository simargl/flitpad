#include "Dialogs.h"

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <algorithm>

#include "ColorMath.h"
#include "FlatLook.h"
#include "Theme.h"

namespace Dialogs {

namespace {

int g_open = 0;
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

class Box : public Fl_Group {
public:
    Box(const std::string& title, const std::string& message, const std::vector<std::string>& buttons, int primary,
        int cancel, int danger, bool with_input, const std::string& initial)
        : Fl_Group(0, 0, 10, 10), title_(title), message_(message), buttons_(buttons), sel_(primary), cancel_(cancel),
          danger_(danger), input_(nullptr) {
        box(FL_NO_BOX);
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

    bool finished() const { return done_; }
    int answer() const { return answer_; }
    std::string text() const { return input_ ? input_->value() : std::string(); }

    void start() {
        layout();
        if (input_) { input_->take_focus(); input_->position(static_cast<int>(std::string(input_->value()).size()), 0); }
        else Fl::focus(this);
        redraw();
    }

    void resize(int X, int Y, int W, int H) override { Fl_Widget::resize(X, Y, W, H); layout(); }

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

        for (int i = 6; i >= 1; --i) {   // shadow
            fl_color(Theme::rgb(lerp(sc.bg, 0x000000, 0.10 + 0.07 * (7 - i))));
            fl_rect(dlg_x_ - i, dlg_y_ - i + 2, dlg_w_ + 2 * i, dlg_h_ + 2 * i);
        }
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
            const bool selected = idx == sel_, hot = idx == hover_;
            const bool danger = idx == danger_;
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
            FlatLook::fill_round(bx_[i], by_, bw_[i], BTN_H, 6);
            fl_color(Theme::rgb(fill));
            FlatLook::fill_round(bx_[i] + 1, by_ + 1, bw_[i] - 2, BTN_H - 2, 5);
            fl_font(FL_HELVETICA, 14);
            fl_color(Theme::rgb(text));
            fl_draw(buttons_[i].c_str(), bx_[i], by_, bw_[i], BTN_H, FL_ALIGN_CENTER);
        }
    }

private:
    std::string title_, message_;
    std::vector<std::string> buttons_;
    int sel_, cancel_, danger_;
    Fl_Input* input_;
    bool done_ = false;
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

    void layout() {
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

int run_box(Fl_Window* parent, Box* box, std::string* text_out = nullptr) {
    if (!parent) parent = Fl::first_window();
    if (!parent) { delete box; return -1; }
    ++g_open;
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
    const int answer = box->answer();
    if (text_out) *text_out = box->text();   // read before the box is deleted
    parent->cursor(FL_CURSOR_DEFAULT);
    parent->remove(box);
    delete box;
    parent->redraw();
    --g_open;
    if (previous_focus && previous_focus->window() == parent) previous_focus->take_focus();
    return answer;
}

}  // namespace

bool active() { return g_open > 0; }

int choice(Fl_Window* parent, const std::string& title, const std::string& message,
           const std::vector<std::string>& buttons, int primary, int cancel, int danger) {
    if (buttons.empty()) return -1;
    Box* box = new Box(title, message, buttons, std::max(0, std::min(primary, static_cast<int>(buttons.size()) - 1)), cancel, danger, false, "");
    const int r = run_box(parent, box);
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
    std::string text;
    const int r = run_box(parent, box, &text);
    if (r != 1) return false;
    result = text;
    return true;
}

}  // namespace Dialogs
