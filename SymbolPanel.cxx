#include "SymbolPanel.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <algorithm>

#include "ColorMath.h"
#include "FlatLook.h"
#include "Theme.h"

namespace {

std::string fit(const std::string& s, int max_w) {
    if (static_cast<int>(fl_width(s.c_str())) <= max_w) return s;
    std::string t = s;
    while (!t.empty()) {
        do { t.erase(t.size() - 1); } while (!t.empty() && (static_cast<unsigned char>(t[t.size() - 1]) & 0xC0) == 0x80);
        if (static_cast<int>(fl_width((t + "...").c_str())) <= max_w) return t + "...";
    }
    return "...";
}

// the letter in the little badge in front of a symbol, and the scheme colour it uses
void badge_of(const std::string& kind, const ColorSchemes::Scheme& sc, char& letter, unsigned& rgb) {
    if (kind == "fn") { letter = 'f'; rgb = sc.blue; }
    else if (kind == "method") { letter = 'm'; rgb = sc.cyan; }
    else if (kind == "class") { letter = 'C'; rgb = sc.yellow; }
    else if (kind == "type") { letter = 'T'; rgb = sc.green; }
    else if (kind == "target") { letter = 't'; rgb = sc.orange; }
    else if (!kind.empty() && kind[0] == '#') { letter = '#'; rgb = sc.violet; }
    else { letter = '*'; rgb = sc.magenta; }
}

}  // namespace

class SymbolBrowser : public Fl_Browser {
public:
    SymbolPanel* panel;
    int sb_hover = 0;
    void* hover_item = nullptr;

    SymbolBrowser(int x, int y, int w, int h, SymbolPanel* p) : Fl_Browser(x, y, w, h), panel(p) {}

protected:
    int item_height(void*) const override { return 26; }
    int item_width(void*) const override { return 0; }

    void item_draw(void* item, int X, int Y, int W, int H) const override {
        (void)X; (void)W;
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel_hex = Theme::panel_hex();
        const size_t idx = static_cast<size_t>(lineno(item));
        if (idx == 0 || idx > panel->symbols_.size()) return;
        const Fuzzy::Symbol& sym = panel->symbols_[idx - 1];
        const bool selected = item_selected(item) != 0, hovered = item == hover_item;

        const int right_edge = x() + w() - (scrollbar.visible() ? scrollbar.w() : 0) - 6;
        const int px = x() + 6, py = Y + 1, pw = right_edge - px, ph = H - 2;
        if (pw < 20) return;
        if (selected || hovered) {
            fl_color(Theme::rgb(ColorMath::blend(panel_hex, sc.text, selected ? 0.15 : 0.075)));
            FlatLook::fill_round(px, py, pw, ph, 7);
        }
        char letter; unsigned rgb;
        badge_of(sym.kind, sc, letter, rgb);
        const int bx = px + 9, by = py + (ph - 16) / 2;
        fl_color(Theme::rgb(ColorMath::blend(panel_hex, rgb, 0.22)));
        FlatLook::fill_round(bx, by, 16, 16, 4);
        fl_font(FL_HELVETICA_BOLD, 11);
        fl_color(Theme::rgb(ColorMath::ensure_contrast(ColorMath::blend(panel_hex, rgb, 1.0), ColorMath::blend(panel_hex, rgb, 0.22), 90)));
        const char s[2] = {letter, 0};
        fl_draw(s, bx, by, 16, 16, FL_ALIGN_CENTER);

        fl_font(textfont(), 13);
        const unsigned text = ColorMath::blend(panel_hex, ColorMath::ensure_contrast(sc.text, panel_hex), (selected || hovered) ? 1.0 : Theme::muted(0.84));
        fl_color(Theme::rgb(text));
        const int tx = bx + 16 + 8;
        fl_push_clip(px, py, pw, ph);
        fl_draw(fit(sym.name, px + pw - 8 - tx).c_str(), tx, py + (ph + fl_height()) / 2 - fl_descent());
        fl_pop_clip();
    }

    void draw() override {
        // no dotted focus outline on top of the rows' own selection (see handle)
        const int visible_focus = Fl::visible_focus();
        Fl::visible_focus(0);
        Fl_Browser::draw();
        Fl::visible_focus(visible_focus);
        if (scrollbar.visible()) FlatLook::draw_slim(scrollbar, sb_hover == 1, Fl::pushed() == &scrollbar, Theme::panel_hex());
    }

    int handle(int event) override {
        if (event == FL_ENTER || event == FL_MOVE || event == FL_LEAVE) {
            int now = 0;
            if (event != FL_LEAVE && scrollbar.visible() && Fl::event_inside(&scrollbar)) now = 1;
            if (now != sb_hover) { sb_hover = now; redraw(); }
            void* over = (event == FL_LEAVE || now) ? nullptr : find_item(Fl::event_y());
            if (over != hover_item) { hover_item = over; redraw(); }
            if (window()) window()->cursor(over ? FL_CURSOR_HAND : FL_CURSOR_DEFAULT);
        }
        // the rows draw their own selection; FLTK's dotted focus outline would sit on top of it
        const int visible_focus = Fl::visible_focus();
        Fl::visible_focus(0);
        const int r = Fl_Browser::handle(event);
        Fl::visible_focus(visible_focus);
        return r;
    }

};

SymbolPanel::SymbolPanel(int x, int y, int w, int h) : Fl_Group(x, y, w, h) {
    box(FL_NO_BOX);
    list_ = new SymbolBrowser(x, y + HEADER_H, w, std::max(0, h - HEADER_H), this);
    list_->box(FL_FLAT_BOX);
    list_->type(FL_HOLD_BROWSER);
    list_->scrollbar_size(10);
    list_->selection_color(Theme::rgb(Theme::panel_hex()));   // rows draw their own selection
    list_->callback(list_cb, this);
    end();
    apply_theme();
}

void SymbolPanel::apply_theme() {
    list_->color(Theme::rgb(Theme::panel_hex()));
    list_->textcolor(Theme::rgb(Theme::scheme().text));
    list_->selection_color(Theme::rgb(Theme::panel_hex()));
    redraw();
}

void SymbolPanel::set_symbols(const std::vector<Fuzzy::Symbol>& symbols) {
    // keep the scroll position when nothing but line numbers moved (typing in a file)
    bool same = symbols.size() == symbols_.size();
    for (size_t i = 0; same && i < symbols.size(); ++i) same = symbols[i].name == symbols_[i].name && symbols[i].kind == symbols_[i].kind;
    const bool lines_same = same && [&]() { for (size_t i = 0; i < symbols.size(); ++i) if (symbols[i].line != symbols_[i].line) return false; return true; }();
    symbols_ = symbols;
    if (lines_same) return;
    if (!same) {
        const int top = list_->topline();
        list_->clear();
        for (size_t i = 0; i < symbols_.size(); ++i) list_->add(symbols_[i].name.c_str(), reinterpret_cast<void*>(i + 1));
        list_->hover_item = nullptr;
        if (top > 1 && top <= list_->size()) list_->topline(top);
        current_ = -1;
    }
    redraw();
}

void SymbolPanel::set_current_line(int line0) {
    const int idx = Fuzzy::symbol_at_line(symbols_, line0);
    if (idx == current_) return;
    current_ = idx;
    if (idx < 0) { list_->deselect(); }
    else {
        list_->select(idx + 1, 1);
        if (!Fl::belowmouse() || Fl::belowmouse() != list_) list_->middleline(idx + 1);
    }
    list_->redraw();
}

void SymbolPanel::set_collapsed(bool c) {
    if (c == collapsed_) return;
    collapsed_ = c;
    if (on_toggle) on_toggle();
}

void SymbolPanel::place(int x, int y, int w, int h) {
    resize(x, y, w, h);
    layout_list();
}

void SymbolPanel::layout_list() {
    Fl_Widget* lw = list_;   // Fl_Browser::show(int)/visible(int) hide the plain ones
    if (collapsed_ || h() <= HEADER_H) { lw->hide(); return; }
    list_->resize(x(), y() + HEADER_H, w(), h() - HEADER_H);
    lw->show();
}

void SymbolPanel::list_cb(Fl_Widget*, void* data) {
    SymbolPanel* self = static_cast<SymbolPanel*>(data);
    const int v = self->list_->value();
    if (v <= 0) return;
    const size_t idx = reinterpret_cast<size_t>(self->list_->data(v));
    if (idx == 0 || idx > self->symbols_.size()) return;
    self->current_ = static_cast<int>(idx) - 1;
    if (self->on_pick) self->on_pick(self->symbols_[idx - 1].line + 1);
}

int SymbolPanel::handle(int event) {
    const bool in_header = Fl::event_y() >= y() && Fl::event_y() < y() + HEADER_H;
    switch (event) {
        case FL_ENTER:
        case FL_MOVE: {
            const bool h = in_header;
            if (h != hover_header_) { hover_header_ = h; damage(FL_DAMAGE_ALL, x(), y(), w(), HEADER_H); }
            if (in_header && window()) window()->cursor(FL_CURSOR_HAND);
            break;
        }
        case FL_LEAVE:
            if (hover_header_) { hover_header_ = false; damage(FL_DAMAGE_ALL, x(), y(), w(), HEADER_H); }
            break;
        case FL_PUSH:
            if (in_header && Fl::event_button() == FL_LEFT_MOUSE) { set_collapsed(!collapsed_); return 1; }
            break;
        default: break;
    }
    return Fl_Group::handle(event);
}

void SymbolPanel::draw() {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    if (damage() & FL_DAMAGE_ALL) {
        fl_color(Theme::rgb(panel));
        fl_rectf(x(), y(), w(), h());
    }
    // header strip: a rule above, the chevron, "SYMBOLS", and the count on the right
    fl_color(Theme::rgb(panel));
    fl_rectf(x(), y(), w(), HEADER_H);
    fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.14)));
    fl_rectf(x(), y(), w(), 1);
    const unsigned ink = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, hover_header_ ? 0.95 : Theme::muted(0.62)), panel, 50);
    fl_color(Theme::rgb(ink));
    const int cx = x() + 6 + 9 + 4, cy = y() + HEADER_H / 2 + 1;
    if (collapsed_) fl_polygon(cx - 2, cy - 4, cx - 2, cy + 4, cx + 3, cy);   // points right
    else fl_polygon(cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);              // points down
    fl_font(FL_HELVETICA_BOLD, 11);
    fl_draw("SYMBOLS", cx + 14, cy + 4);
    if (!symbols_.empty()) {
        const std::string n = std::to_string(symbols_.size()) + (symbols_.size() >= 5000 ? "+" : "");   // 5000 is the scan limit
        fl_font(FL_HELVETICA, 11);
        fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, Theme::muted(0.45))));
        fl_draw(n.c_str(), x() + w() - 10 - static_cast<int>(fl_width(n.c_str())), cy + 4);
    }
    if (!collapsed_ && static_cast<Fl_Widget*>(list_)->visible()) draw_child(*list_);
}
