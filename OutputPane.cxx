#include "OutputPane.h"

#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_draw.H>
#include <algorithm>

#include "CodeEditor.h"
#include "FindBar.h"
#include "FlatLook.h"
#include "RunLogic.h"
#include "Theme.h"

namespace {

const char NORMAL_S = 'A', ERROR_S = 'B', WARNING_S = 'C', LOCATION_S = 'D', NOTE_S = 'E';
const int MAX_CHARS = 3 * 1024 * 1024;   // older output is dropped beyond this

}  // namespace

// Read-only text view: the CodeEditor look (slim scrollbars, selection) without editing.
class OutputView : public CodeEditor {
public:
    std::function<void(const std::string&)> on_activate;
    Fl_Text_Buffer* text;
    Fl_Text_Buffer* styles;
    Fl_Text_Editor::Style_Table_Entry table[5];
    std::string tail;   // the unfinished last line, already in the buffers

    OutputView(int x, int y, int w, int h) : CodeEditor(x, y, w, h), text(new Fl_Text_Buffer()), styles(new Fl_Text_Buffer()) {
        apply_theme(14, FL_COURIER);   // fills the style table: it must be valid before the display measures it
        buffer(text);
        highlight_data(styles, table, 5, NORMAL_S, 0, 0);
        box(FL_FLAT_BOX);
        linenumber_width(0);
        guides = false;
        line_marker = false;
        bracket_match = false;
        hide_cursor();
        wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
        scrollbar_width(12);
    }
    // The buffers are deleted by OutputPane, after this widget is gone (the display still uses them while it is destroyed).

    void apply_theme(int size, int font) {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned bg = sc.bg;
        const unsigned diff = sc.dark ? 90 : 120;
        const unsigned cols[5] = {sc.text, sc.red, sc.yellow, sc.blue, ColorMath::blend(bg, sc.text, 0.55)};
        for (int i = 0; i < 5; ++i) {
            table[i].color = Theme::rgb(ColorMath::ensure_contrast(cols[i], bg, static_cast<int>(diff)));
            table[i].font = font;
            table[i].size = size;
            table[i].attr = 0;
        }
        color(Theme::editor_bg());
        textcolor(Theme::text_strong());
        textfont(font);
        textsize(size);
        selection_color(Theme::selection());
        redraw();
    }

    void clear_all() {
        styles->text("");
        text->text("");
        tail.clear();
    }

    // Adds text; whole lines get a colour from what they say, the unfinished last line stays plain until it ends.
    void add(const std::string& chunk, bool note) {
        if (chunk.empty()) return;
        std::string all = tail + chunk;
        const int old_len = text->length();
        const int keep = old_len - static_cast<int>(tail.size());
        styles->remove(keep, old_len);
        text->remove(keep, old_len);
        std::string new_text, new_styles;
        size_t pos = 0;
        while (pos < all.size()) {
            const size_t nl = all.find('\n', pos);
            if (nl == std::string::npos) break;
            const std::string line = all.substr(pos, nl - pos);
            char style = NORMAL_S;
            if (note) style = NOTE_S;
            else {
                const RunLogic::LineKind kind = RunLogic::classify(line);
                std::string p; int ln, col;
                if (kind == RunLogic::ERROR_LINE) style = ERROR_S;
                else if (kind == RunLogic::WARNING_LINE) style = WARNING_S;
                else if (RunLogic::parse_location(line, p, ln, col)) style = LOCATION_S;
            }
            new_text.append(all, pos, nl - pos + 1);
            new_styles.append(nl - pos + 1, style);
            pos = nl + 1;
        }
        tail = all.substr(pos);
        new_text += tail;
        new_styles.append(tail.size(), note ? NOTE_S : NORMAL_S);
        styles->append(new_styles.c_str());
        text->append(new_text.c_str());
        trim();
        insert_position(text->length());
        show_insert_position();
    }

    int handle(int event) override {
        switch (event) {
            case FL_PASTE: return 1;   // read-only
            case FL_PUSH:
                if (Fl::event_clicks() > 0 && Fl::event_button() == FL_LEFT_MOUSE) {
                    const int pos = position_at(Fl::event_x(), Fl::event_y());
                    const int a = text->line_start(pos), b = text->line_end(pos);
                    const std::string line = text->text_range(a, b) ? take(text->text_range(a, b)) : std::string();
                    const int ret = CodeEditor::handle(event);
                    if (on_activate && !line.empty()) on_activate(line);
                    return ret;
                }
                break;
            case FL_KEYBOARD: {
                const int key = Fl::event_key(), state = Fl::event_state();
                const bool ctrl = (state & (FL_CTRL | FL_META)) != 0;
                if (ctrl && (key == 'c' || key == 'C' || key == 'a' || key == 'A' || key == FL_Insert)) break;   // copy, select all
                const bool navigation = key == FL_Up || key == FL_Down || key == FL_Left || key == FL_Right || key == FL_Page_Up ||
                                        key == FL_Page_Down || key == FL_Home || key == FL_End;
                if (navigation) break;
                const char* t = Fl::event_text();
                if ((t && t[0] >= 32) || key == FL_BackSpace || key == FL_Delete || key == FL_Enter || key == FL_KP_Enter || key == FL_Tab)
                    return 1;   // swallowed: nothing is typed into the output
                if (ctrl && (key == 'v' || key == 'V' || key == 'x' || key == 'X' || key == 'z' || key == 'Z' || key == 'y' || key == 'Y')) return 1;
                return 0;   // window shortcuts (F5, Ctrl+Tab ...) still work
            }
            default: break;
        }
        return CodeEditor::handle(event);
    }

private:
    static std::string take(char* s) { std::string r(s); free(s); return r; }

    void trim() {
        if (text->length() <= MAX_CHARS) return;
        int cut = text->line_end(MAX_CHARS / 4) + 1;
        cut = std::min(cut, text->length());
        styles->remove(0, cut);
        text->remove(0, cut);
    }
};

OutputPane::OutputPane() : Fl_Group(0, 0, 10, 10), input_(nullptr), view_(nullptr), running_(false), hover_(NONE) {
    box(FL_NO_BOX);
    input_ = new FindInput(0, 0, 10, 10);
    input_->box(FL_FLAT_BOX);
    input_->textsize(13);
    input_->textfont(FL_HELVETICA);
    input_->when(FL_WHEN_ENTER_KEY);
    input_->on_key = [this](int key, int state) {
        if (key == FL_Enter || key == FL_KP_Enter) {
            if (hooks.run) hooks.run(command());
            return true;
        }
        if (key == FL_Escape) { if (hooks.close) hooks.close(); return true; }   // hides the panel; the editor gets the keyboard back
        if (key == (FL_F + 5) && (state & FL_SHIFT)) { if (hooks.stop) hooks.stop(); return true; }
        return false;
    };
    view_ = new OutputView(0, 0, 10, 10);
    view_->on_activate = [this](const std::string& line) { if (hooks.activate) hooks.activate(line); };
    end();
    resizable(nullptr);
    apply_theme();
    hide();
}

OutputPane::~OutputPane() {
    Fl_Text_Buffer* text = view_->text;
    Fl_Text_Buffer* styles = view_->styles;
    remove(view_);
    delete view_;
    view_ = nullptr;
    delete text;
    delete styles;
}

void OutputPane::set_command(const std::string& c) { input_->value(c.c_str()); }
std::string OutputPane::command() const { return input_->value(); }
void OutputPane::focus_command() { input_->take_focus(); input_->position(static_cast<int>(command().size()), 0); }
bool OutputPane::command_has_focus() const { return Fl::focus() == input_; }

void OutputPane::clear() { view_->clear_all(); }
void OutputPane::append(const std::string& text) { view_->add(text, false); }
void OutputPane::append_note(const std::string& text) { view_->add(text, true); }
void OutputPane::set_running(bool r) { running_ = r; redraw(); }
void OutputPane::set_status(const std::string& s) { status_ = s; redraw(); }
void OutputPane::set_font(int font, int size) { view_->apply_theme(size, font); }

void OutputPane::apply_theme() {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned field = ColorMath::blend(Theme::panel_hex(), sc.bg, 0.55);
    input_->color(Theme::rgb(field));
    input_->textcolor(Theme::rgb(sc.text));
    input_->cursor_color(Theme::rgb(sc.cursor));
    input_->selection_color(Theme::selection());
    view_->apply_theme(view_->textsize(), view_->textfont());
    redraw();
}

void OutputPane::resize(int X, int Y, int W, int H) {
    Fl_Group::resize(X, Y, W, H);
    layout_children();
}

void OutputPane::button_rect(Part p, int& bx, int& by, int& bw, int& bh) const {
    fl_font(FL_HELVETICA, 13);
    const int pad = 10;
    const int w_close = static_cast<int>(fl_width("Close")) + 2 * pad;
    const int w_clear = static_cast<int>(fl_width("Clear")) + 2 * pad;
    const int w_run = static_cast<int>(std::max(fl_width("Run"), fl_width("Stop"))) + 2 * pad;
    bh = HEADER_H - 12;
    by = y() + 6;
    int right = x() + w() - 8;
    bx = 0; bw = 0;
    if (p == CLOSE) { bw = w_close; bx = right - bw; return; }
    right -= w_close + 2;
    if (p == CLEAR) { bw = w_clear; bx = right - bw; return; }
    right -= w_clear + 2;
    if (p == RUN_STOP) { bw = w_run; bx = right - bw; }
}

void OutputPane::layout_children() {
    int bx, by, bw, bh;
    button_rect(RUN_STOP, bx, by, bw, bh);
    fl_font(FL_HELVETICA, 13);
    const int label_w = static_cast<int>(fl_width("Run")) + 24;
    const int status_w = std::min(260, std::max(0, (bx - 8 - x() - label_w) / 3));
    const int in_x = x() + label_w, in_r = bx - 8 - status_w;
    input_->resize(in_x, y() + 5, std::max(40, in_r - in_x), HEADER_H - 10);
    view_->resize(x(), y() + HEADER_H, w(), std::max(0, h() - HEADER_H));
}

OutputPane::Part OutputPane::part_at(int ex, int ey) const {
    const Part parts[3] = {RUN_STOP, CLEAR, CLOSE};
    for (int i = 0; i < 3; ++i) {
        int bx, by, bw, bh;
        button_rect(parts[i], bx, by, bw, bh);
        if (ex >= bx && ex < bx + bw && ey >= by && ey < by + bh) return parts[i];
    }
    return NONE;
}

int OutputPane::handle(int event) {
    switch (event) {
        case FL_ENTER:
        case FL_MOVE: {
            const bool in_header = Fl::event_y() < y() + HEADER_H;
            if (in_header && window() && !Fl::event_inside(input_)) window()->cursor(FL_CURSOR_DEFAULT);
            const Part p = in_header ? part_at(Fl::event_x(), Fl::event_y()) : NONE;
            if (p != hover_) { hover_ = p; redraw(); }
            break;
        }
        case FL_LEAVE:
            if (hover_ != NONE) { hover_ = NONE; redraw(); }
            break;
        case FL_PUSH:
            if (Fl::event_button() == FL_LEFT_MOUSE && Fl::event_y() < y() + HEADER_H) {
                const Part p = part_at(Fl::event_x(), Fl::event_y());
                if (p == RUN_STOP) { if (running_) { if (hooks.stop) hooks.stop(); } else if (hooks.run) hooks.run(command()); return 1; }
                if (p == CLEAR) { clear(); return 1; }
                if (p == CLOSE) { if (hooks.close) hooks.close(); return 1; }
            }
            break;
        case FL_KEYBOARD:
            if (Fl::event_key() == FL_Escape) { if (hooks.close) hooks.close(); return 1; }
            break;
        default: break;
    }
    return Fl_Group::handle(event);
}

void OutputPane::draw() {
    // Only a child changed (the text field's selection, new output): redraw just that. Painting the
    // header again here would erase the field and the status text, and the field only repaints the part it changed.
    if (damage() == FL_DAMAGE_CHILD) {
        for (int i = 0; i < children(); ++i) update_child(*child(i));
        return;
    }
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    fl_color(Theme::rgb(panel));
    fl_rectf(x(), y(), w(), HEADER_H);
    fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.14)));
    fl_rectf(x(), y(), w(), 1);   // rule between editor and panel
    fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.10)));
    fl_rectf(x(), y() + HEADER_H - 1, w(), 1);

    const unsigned label = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, Theme::muted(0.75)), panel);
    fl_font(FL_HELVETICA_BOLD, 13);
    fl_color(Theme::rgb(label));
    fl_draw("Run", x() + 12, y(), 40, HEADER_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    int bx, by, bw, bh;
    if (!status_.empty()) {
        button_rect(RUN_STOP, bx, by, bw, bh);
        const int sx = input_->x() + input_->w() + 8;
        fl_font(FL_HELVETICA, 12);
        fl_color(Theme::rgb(label));
        fl_push_clip(sx, y(), std::max(0, bx - 8 - sx), HEADER_H);
        fl_draw(status_.c_str(), sx, y(), std::max(0, bx - 8 - sx), HEADER_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        fl_pop_clip();
    }

    const Part parts[3] = {RUN_STOP, CLEAR, CLOSE};
    for (int i = 0; i < 3; ++i) {
        button_rect(parts[i], bx, by, bw, bh);
        const bool hot = hover_ == parts[i];
        if (hot) {
            fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.14)));
            FlatLook::fill_round(bx, by, bw, bh, 5);
        }
        unsigned col = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, hot ? 1.0 : Theme::muted(0.85)), panel);
        if (parts[i] == RUN_STOP) col = ColorMath::ensure_contrast(running_ ? sc.red : sc.green, panel, sc.dark ? 90 : 150);
        fl_color(Theme::rgb(col));
        fl_font(FL_HELVETICA, 13);
        const char* text = parts[i] == RUN_STOP ? (running_ ? "Stop" : "Run") : (parts[i] == CLEAR ? "Clear" : "Close");
        fl_draw(text, bx, by, bw, bh, FL_ALIGN_CENTER);
    }
    for (int i = 0; i < children(); ++i) draw_child(*child(i));   // the header was repainted: every child in full
}
