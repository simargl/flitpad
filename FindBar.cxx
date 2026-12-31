#include "FindBar.h"
#include "CodeEditor.h"
#include "Theme.h"

#include <FL/fl_draw.H>
#include <algorithm>
#include <cstdlib>

namespace {

const int PAD = 8, FIELD_H = 26, GAP = 4, COUNT_W = 84, BTN = 24, CHEV_W = 24;
const unsigned ERROR_RED = 0xE5534B;

unsigned lerp(unsigned a, unsigned b, double t) { return ColorMath::blend(a, b, t); }

bool is_word_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || (static_cast<unsigned char>(c) >= 0x80); }

}  // namespace

FindBar::FindBar()
    : Fl_Group(0, 0, 400, 42), truncated_(false), dirty_(false), replace_mode_(false), cur_(-1), anchor_(0),
      hover_(NONE), pressed_(NONE), area_x_(0), area_y_(0), area_w_(600), shown_in_(nullptr) {
    box(FL_NO_BOX);
    find_in_ = new FindInput(0, 0, 10, 10);
    repl_in_ = new FindInput(0, 0, 10, 10);
    FindInput* ins[2] = {find_in_, repl_in_};
    for (int i = 0; i < 2; ++i) {
        ins[i]->box(FL_FLAT_BOX);
        ins[i]->textsize(13);
        ins[i]->textfont(FL_HELVETICA);
        ins[i]->when(FL_WHEN_CHANGED);
        ins[i]->callback(input_cb, this);
    }
    find_in_->on_key = [this](int k, int s) { return find_key(k, s); };
    repl_in_->on_key = [this](int k, int s) { return repl_key(k, s); };
    end();
    resizable(nullptr);
    repl_in_->hide();
    hide();
}

FindBar::~FindBar() { Fl::remove_timeout(timer_cb, this); }

CodeEditor* FindBar::editor() const { return hooks.editor ? hooks.editor() : nullptr; }

bool FindBar::has_query() const { return find_in_->value() && *find_in_->value(); }

void FindBar::flash(const std::string& msg) { if (hooks.message) hooks.message(msg); }

// ---------------------------------------------------------------------------
// layout
// ---------------------------------------------------------------------------

void FindBar::place(int area_x, int area_y, int area_w) {
    area_x_ = area_x; area_y_ = area_y; area_w_ = area_w;
    relayout();
}

void FindBar::relayout() {
    const int rows = replace_mode_ ? 2 : 1;
    const int bw = std::max(300, std::min(520, area_w_ - 40));
    const int bh = PAD * 2 + rows * FIELD_H + (rows - 1) * GAP;
    const int bx = area_x_ + area_w_ - bw - 22;   // clear of the scrollbar
    const int by = area_y_ + 4;
    resize(bx, by, bw, bh);

    const int fx = bx + CHEV_W + 4;
    const int rx = bx + bw - PAD - (COUNT_W + 3 * BTN + 3 * 2);
    chevron_r_ = Rect(bx + 2, by, CHEV_W, bh);
    const int y1 = by + PAD;
    field1_ = Rect(fx, y1, rx - GAP - fx, FIELD_H);
    count_r_ = Rect(rx, y1, COUNT_W, FIELD_H);
    prev_r_ = Rect(rx + COUNT_W + 2, y1, BTN, FIELD_H);
    next_r_ = Rect(prev_r_.x + BTN + 2, y1, BTN, FIELD_H);
    close_r_ = Rect(next_r_.x + BTN + 2, y1, BTN, FIELD_H);
    const int tw = 22, ty = y1 + 2, th = FIELD_H - 4;
    regex_r_ = Rect(field1_.x + field1_.w - tw - 3, ty, tw, th);
    word_r_ = Rect(regex_r_.x - tw - 1, ty, tw, th);
    case_r_ = Rect(word_r_.x - tw - 1, ty, tw, th);
    find_in_->resize(field1_.x + 3, field1_.y + 4, case_r_.x - field1_.x - 6, FIELD_H - 8);

    const int y2 = y1 + FIELD_H + GAP;
    field2_ = Rect(fx, y2, field1_.w, FIELD_H);
    repl_r_ = Rect(rx, y2, 58, FIELD_H);
    repl_all_r_ = Rect(rx + 62, y2, 36, FIELD_H);
    repl_files_r_ = Rect(rx + 102, y2, 60, FIELD_H);
    repl_in_->resize(field2_.x + 3, field2_.y + 4, field2_.w - 6, FIELD_H - 8);
    if (replace_mode_) repl_in_->show(); else repl_in_->hide();
    init_sizes();
}

void FindBar::set_replace_mode(bool on) {
    if (replace_mode_ == on) return;
    replace_mode_ = on;
    relayout();
    if (Fl_Group* p = parent()) p->redraw();
    redraw();
}

void FindBar::apply_theme() {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned field = lerp(Theme::panel_hex(), sc.bg, 0.55);
    FindInput* ins[2] = {find_in_, repl_in_};
    for (int i = 0; i < 2; ++i) {
        ins[i]->color(Theme::rgb(field));
        ins[i]->textcolor(Theme::rgb(sc.text));
        ins[i]->cursor_color(Theme::rgb(sc.cursor));
        ins[i]->selection_color(Theme::selection());
    }
    redraw();
}

// ---------------------------------------------------------------------------
// opening, closing
// ---------------------------------------------------------------------------

void FindBar::open(bool replace_mode) {
    CodeEditor* ed = editor();
    const bool was_open = visible();
    std::string seed;
    if (ed && ed->buffer()) {
        Fl_Text_Buffer* buf = ed->buffer();
        int s = 0, e = 0;
        if (buf->selection_position(&s, &e) && e > s && e - s <= 200) {
            char* t = buf->text_range(s, e);
            seed = t ? t : "";
            free(t);
            if (seed.find('\n') != std::string::npos) seed.clear();
        } else if (!was_open && !has_query()) {
            int p = ed->insert_position();
            int a = p, b = p;
            while (a > 0 && is_word_char(buf->byte_at(a - 1))) --a;
            while (b < buf->length() && is_word_char(buf->byte_at(b))) ++b;
            if (b > a && b - a <= 100) { char* t = buf->text_range(a, b); seed = t ? t : ""; free(t); }
        }
        anchor_ = (s < e) ? s : ed->insert_position();
    }
    if (!seed.empty()) find_in_->value((opts_.regex ? FindEngine::escape_regex(seed) : seed).c_str());

    apply_theme();
    set_replace_mode(replace_mode || (was_open && replace_mode_));
    show();
    relayout();
    if (Fl_Group* p = parent()) p->redraw();

    if (replace_mode_ && has_query()) {
        repl_in_->take_focus();
        repl_in_->position(repl_in_->size(), 0);
    } else {
        find_in_->take_focus();
        find_in_->position(find_in_->size(), 0);   // all selected
    }
    recompute(!seed.empty() || !was_open);
}

void FindBar::close() {
    if (!visible()) return;
    Fl::remove_timeout(timer_cb, this);
    attach(nullptr);
    hide();
    if (Fl_Group* p = parent()) p->redraw();
    if (hooks.closed) hooks.closed();
}

// ---------------------------------------------------------------------------
// searching
// ---------------------------------------------------------------------------

void FindBar::attach(CodeEditor* ed) {
    if (shown_in_ && shown_in_ != ed) { shown_in_->find_matches = nullptr; shown_in_->redraw(); }
    shown_in_ = ed;
    if (ed) { ed->find_matches = &matches_; ed->redraw(); }
}

void FindBar::detach(CodeEditor* ed) {
    if (shown_in_ == ed) { ed->find_matches = nullptr; shown_in_ = nullptr; }
}

int FindBar::index_of_selection(CodeEditor* ed) const {
    int s = 0, e = 0;
    if (!ed || !ed->buffer() || !ed->buffer()->selection_position(&s, &e)) return -1;
    size_t lo = 0, hi = matches_.size();
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (matches_[mid].start < s) lo = mid + 1; else hi = mid;
    }
    return (lo < matches_.size() && matches_[lo].start == s && matches_[lo].end == e) ? static_cast<int>(lo) : -1;
}

void FindBar::recompute(bool select_nearest) {
    Fl::remove_timeout(timer_cb, this);
    CodeEditor* ed = editor();
    matches_.clear();
    cur_ = -1;
    error_.clear();
    truncated_ = false;
    dirty_ = false;
    if (ed && ed->buffer() && has_query()) {
        char* t = ed->buffer()->text();
        const std::string text = t ? t : "";
        free(t);
        FindEngine::find_all(text, find_in_->value(), opts_, matches_, &error_, 20000, &truncated_);
    }
    attach(visible() ? ed : nullptr);
    if (ed && select_nearest && !matches_.empty()) {
        size_t i = 0;
        while (i < matches_.size() && matches_[i].start < anchor_) ++i;
        select_match(i < matches_.size() ? static_cast<int>(i) : 0);
    } else {
        cur_ = index_of_selection(ed);
    }
    redraw();
    if (ed) ed->redraw();
}

void FindBar::select_match(int index) {
    CodeEditor* ed = editor();
    if (!ed || index < 0 || index >= static_cast<int>(matches_.size())) return;
    const FindEngine::Match& m = matches_[static_cast<size_t>(index)];
    cur_ = index;
    ed->buffer()->select(m.start, m.end);
    ed->insert_position(m.end);
    ed->center_on(m.start);
    ed->redraw();
    if (ed->on_caret) ed->on_caret();   // status bar
    redraw();
}

void FindBar::go(bool backwards) {
    CodeEditor* ed = editor();
    if (!ed) return;
    if (dirty_) recompute(false);
    if (matches_.empty()) return;
    const int sel = index_of_selection(ed);
    const int n = static_cast<int>(matches_.size());
    int idx = -1;
    bool wrapped = false;
    if (!backwards) {
        const int base = sel >= 0 ? matches_[static_cast<size_t>(sel)].end : ed->insert_position();
        for (int i = 0; i < n; ++i) if (matches_[static_cast<size_t>(i)].start >= base) { idx = i; break; }
        if (idx < 0) { idx = 0; wrapped = true; }
    } else {
        const int base = sel >= 0 ? matches_[static_cast<size_t>(sel)].start : ed->insert_position();
        for (int i = n - 1; i >= 0; --i) if (matches_[static_cast<size_t>(i)].start < base) { idx = i; break; }
        if (idx < 0) { idx = n - 1; wrapped = true; }
    }
    select_match(idx);
    anchor_ = matches_[static_cast<size_t>(idx)].start;
    if (wrapped) flash(backwards ? "Search wrapped to the bottom" : "Search wrapped to the top");
}

void FindBar::find_again(bool backwards) {
    if (!has_query()) { open(false); return; }
    if (!visible()) recompute(false);   // closed: matches were dropped
    go(backwards);
}

void FindBar::replace_one() {
    CodeEditor* ed = editor();
    if (!ed || !has_query()) return;
    if (dirty_) recompute(false);
    const int sel = index_of_selection(ed);
    if (sel < 0) { go(false); return; }
    const FindEngine::Match m = matches_[static_cast<size_t>(sel)];
    char* t = ed->buffer()->text();
    const std::string text = t ? t : "";
    free(t);
    const std::string with = FindEngine::expand(text, m, find_in_->value(), repl_in_->value(), opts_);
    ed->buffer()->unselect();
    ed->buffer()->replace(m.start, m.end, with.c_str());
    ed->insert_position(m.start + static_cast<int>(with.size()));
    anchor_ = m.start + static_cast<int>(with.size());
    recompute(false);
    go(false);
}

// Every open file; each file's change is one edit in that tab's own undo history (Ctrl+Z there undoes it).
void FindBar::replace_in_all_files() {
    if (!has_query()) return;
    std::vector<CodeEditor*> eds = hooks.all_editors ? hooks.all_editors() : std::vector<CodeEditor*>();
    if (eds.empty()) return;
    CodeEditor* cur = editor();

    struct Change { CodeEditor* ed; int a, b, n; std::string piece; };
    std::vector<Change> plan;
    int total = 0;
    std::string err;
    for (size_t i = 0; i < eds.size(); ++i) {
        char* t = eds[i]->buffer()->text();
        const std::string text = t ? t : "";
        free(t);
        Change c = { eds[i], 0, 0, 0, std::string() };
        c.n = FindEngine::replace_all(text, find_in_->value(), repl_in_->value(), opts_, c.a, c.b, c.piece, &err);
        if (c.n < 0) { flash(err); return; }     // an invalid pattern fails the same way everywhere: nothing was changed
        if (c.n == 0) continue;
        total += c.n;
        plan.push_back(c);
    }
    if (plan.empty()) { flash(std::string("Not found in any open file: ") + find_in_->value()); return; }
    const std::string what = std::to_string(total) + (total == 1 ? " occurrence" : " occurrences") + " in " +
                             std::to_string(plan.size()) + (plan.size() == 1 ? " file" : " files");

    for (size_t i = 0; i < plan.size(); ++i) {
        CodeEditor* ed = plan[i].ed;
        const int caret = ed->insert_position();
        ed->buffer()->unselect();
        ed->buffer()->replace(plan[i].a, plan[i].b, plan[i].piece.c_str());
        ed->insert_position(std::min(caret, ed->buffer()->length()));
    }
    if (cur) cur->show_insert_position();
    recompute(false);
    flash("Replaced " + what);
}

void FindBar::replace_all() {
    CodeEditor* ed = editor();
    if (!ed || !has_query()) return;
    char* t = ed->buffer()->text();
    const std::string text = t ? t : "";
    free(t);
    int a = 0, b = 0;
    std::string piece, err;
    const int n = FindEngine::replace_all(text, find_in_->value(), repl_in_->value(), opts_, a, b, piece, &err);
    if (n < 0) { flash(err); return; }
    if (n == 0) { flash(std::string("Not found: ") + find_in_->value()); return; }
    const int caret = ed->insert_position();
    ed->buffer()->unselect();
    ed->buffer()->replace(a, b, piece.c_str());
    ed->insert_position(std::min(caret, ed->buffer()->length()));
    ed->show_insert_position();
    recompute(false);
    flash("Replaced " + std::to_string(n) + (n == 1 ? " occurrence" : " occurrences"));
}

void FindBar::toggle_case() { opts_.match_case = !opts_.match_case; recompute(true); }
void FindBar::toggle_word() { opts_.whole_word = !opts_.whole_word; recompute(true); }
void FindBar::toggle_regex() { opts_.regex = !opts_.regex; recompute(true); }

void FindBar::buffer_changed() {
    if (!visible()) return;
    dirty_ = true;
    Fl::remove_timeout(timer_cb, this);
    Fl::add_timeout(0.15, timer_cb, this);
}

void FindBar::editor_switched() {
    if (!visible()) return;
    CodeEditor* ed = editor();
    if (ed && ed->buffer()) {
        int s = 0, e = 0;
        anchor_ = ed->buffer()->selection_position(&s, &e) ? s : ed->insert_position();
    }
    recompute(false);
}

void FindBar::sync_editor() {
    if (visible() && editor() != shown_in_) editor_switched();
}

void FindBar::timer_cb(void* data) { static_cast<FindBar*>(data)->recompute(false); }

void FindBar::input_cb(Fl_Widget* w, void* data) {
    FindBar* self = static_cast<FindBar*>(data);
    if (w == self->find_in_) self->recompute(true);
}

// ---------------------------------------------------------------------------
// keys and mouse
// ---------------------------------------------------------------------------

bool FindBar::find_key(int key, int state) {
    const bool shift = (state & FL_SHIFT) != 0, alt = (state & FL_ALT) != 0, ctrl = (state & FL_CTRL) != 0;
    if (key == FL_Escape) { close(); return true; }
    if (key == FL_Enter || key == FL_KP_Enter) {
        if (ctrl && replace_mode_) { replace_all(); return true; }
        go(shift);
        return true;
    }
    if (alt && !ctrl) {
        if (key == 'c' || key == 'C') { toggle_case(); return true; }
        if (key == 'w' || key == 'W') { toggle_word(); return true; }
        if (key == 'r' || key == 'R') { toggle_regex(); return true; }
    }
    if (key == FL_Tab && !shift && replace_mode_) { repl_in_->take_focus(); return true; }
    return false;
}

bool FindBar::repl_key(int key, int state) {
    const bool alt = (state & FL_ALT) != 0, ctrl = (state & FL_CTRL) != 0;
    if (key == FL_Escape) { close(); return true; }
    if (key == FL_Enter || key == FL_KP_Enter) {
        if (ctrl && (state & FL_SHIFT)) replace_in_all_files();
        else if (ctrl) replace_all();
        else replace_one();
        return true;
    }
    if (alt && !ctrl) {
        if (key == 'c' || key == 'C') { toggle_case(); return true; }
        if (key == 'w' || key == 'W') { toggle_word(); return true; }
        if (key == 'r' || key == 'R') { toggle_regex(); return true; }
    }
    if (key == FL_Tab) { find_in_->take_focus(); return true; }
    return false;
}

FindBar::Part FindBar::part_at(int ex, int ey) const {
    if (chevron_r_.has(ex, ey)) return CHEVRON;
    if (case_r_.has(ex, ey)) return T_CASE;
    if (word_r_.has(ex, ey)) return T_WORD;
    if (regex_r_.has(ex, ey)) return T_REGEX;
    if (prev_r_.has(ex, ey)) return PREV;
    if (next_r_.has(ex, ey)) return NEXT;
    if (close_r_.has(ex, ey)) return CLOSE;
    if (replace_mode_ && repl_r_.has(ex, ey)) return REPLACE;
    if (replace_mode_ && repl_all_r_.has(ex, ey)) return REPLACE_ALL;
    if (replace_mode_ && repl_files_r_.has(ex, ey)) return REPLACE_FILES;
    return NONE;
}

void FindBar::activate(Part p) {
    switch (p) {
        case CHEVRON: set_replace_mode(!replace_mode_); (replace_mode_ ? repl_in_ : find_in_)->take_focus(); break;
        case T_CASE: toggle_case(); break;
        case T_WORD: toggle_word(); break;
        case T_REGEX: toggle_regex(); break;
        case PREV: go(true); break;
        case NEXT: go(false); break;
        case CLOSE: close(); break;
        case REPLACE: replace_one(); break;
        case REPLACE_ALL: replace_all(); break;
        case REPLACE_FILES: replace_in_all_files(); break;
        default: break;
    }
}

int FindBar::handle(int event) {
    const bool inside = visible() && Fl::event_inside(this);
    switch (event) {
        case FL_ENTER:
        case FL_MOVE: {
            const int h = part_at(Fl::event_x(), Fl::event_y());
            if (h != hover_) { hover_ = h; redraw(); }
            Fl_Group::handle(event);
            return inside ? 1 : 0;
        }
        case FL_LEAVE:
            if (hover_ != NONE) { hover_ = NONE; redraw(); }
            return Fl_Group::handle(event);
        case FL_PUSH: {
            if (!inside) return 0;
            const Part p = part_at(Fl::event_x(), Fl::event_y());
            if (p != NONE) { pressed_ = p; redraw(); return 1; }
            Fl_Group::handle(event);
            return 1;   // never let a click fall through to the editor underneath
        }
        case FL_DRAG:
            if (pressed_ != NONE) return 1;
            break;
        case FL_RELEASE:
            if (pressed_ != NONE) {
                const int p = pressed_;
                pressed_ = NONE;
                redraw();
                if (part_at(Fl::event_x(), Fl::event_y()) == p) activate(static_cast<Part>(p));
                return 1;
            }
            break;
        case FL_MOUSEWHEEL:
            if (inside) return 1;
            break;
        default:
            break;
    }
    return Fl_Group::handle(event);
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------

std::string FindBar::count_text(bool& bad) const {
    bad = false;
    if (!error_.empty()) { bad = true; return "Invalid pattern"; }
    if (!has_query()) return std::string();
    if (matches_.empty()) { bad = true; return "No results"; }
    const std::string total = std::to_string(matches_.size()) + (truncated_ ? "+" : "");
    return cur_ >= 0 ? std::to_string(cur_ + 1) + " of " + total : total + (matches_.size() == 1 ? " result" : " results");
}

void FindBar::draw_button(const Rect& r, Part p, bool active) {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    const bool hot = (hover_ == p), down = (pressed_ == p);
    if (active) {
        fl_color(Theme::rgb(lerp(panel, sc.blue, down ? 0.45 : 0.32)));
        fl_rectf(r.x, r.y, r.w, r.h);
        fl_color(Theme::rgb(lerp(panel, sc.blue, 0.75)));
        fl_rect(r.x, r.y, r.w, r.h);
    } else if (hot || down) {
        fl_color(Theme::rgb(lerp(panel, sc.text, down ? 0.22 : 0.13)));
        fl_rectf(r.x, r.y, r.w, r.h);
    }
}

void FindBar::draw() {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    const unsigned dim = ColorMath::ensure_contrast(lerp(panel, sc.text, 0.62), panel, 70);
    const unsigned fg = ColorMath::ensure_contrast(sc.text, panel);
    const unsigned field_bg = lerp(panel, sc.bg, 0.55);

    // soft shadow, panel, 1px border
    fl_color(Theme::rgb(lerp(sc.bg, 0x000000, 0.40)));
    fl_rect(x() - 1, y(), w() + 2, h() + 2);
    fl_color(Theme::rgb(lerp(sc.bg, 0x000000, 0.22)));
    fl_rect(x(), y() + 1, w(), h() + 2);
    fl_color(Theme::rgb(panel));
    fl_rectf(x(), y(), w(), h());
    fl_color(Theme::rgb(lerp(panel, sc.text, 0.22)));
    fl_rect(x(), y(), w(), h());

    // chevron: right = replace hidden, down = shown
    draw_button(chevron_r_, CHEVRON, false);
    {
        const int cx = chevron_r_.x + chevron_r_.w / 2, cy = chevron_r_.y + chevron_r_.h / 2;
        fl_color(Theme::rgb(hover_ == CHEVRON ? fg : dim));
        if (replace_mode_) fl_polygon(cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
        else fl_polygon(cx - 2, cy - 4, cx - 2, cy + 4, cx + 3, cy);
    }

    bool bad = false;
    const std::string count = count_text(bad);
    const bool regex_bad = !error_.empty();

    // fields
    const Rect fields[2] = {field1_, field2_};
    for (int i = 0; i < (replace_mode_ ? 2 : 1); ++i) {
        const Rect& f = fields[i];
        FindInput* in = i == 0 ? find_in_ : repl_in_;
        fl_color(Theme::rgb(field_bg));
        fl_rectf(f.x, f.y, f.w, f.h);
        unsigned border = lerp(panel, sc.text, 0.18);
        if (Fl::focus() == in) border = lerp(panel, sc.blue, 0.85);
        if (i == 0 && (regex_bad || (bad && has_query()))) border = lerp(panel, ERROR_RED, 0.85);
        fl_color(Theme::rgb(border));
        fl_rect(f.x, f.y, f.w, f.h);
        draw_child(*in);
        if (!in->value() || !*in->value()) {
            fl_font(FL_HELVETICA, 13);
            fl_color(Theme::rgb(dim));
            fl_draw(i == 0 ? "Find" : "Replace", in->x() + 3, in->y() + (in->h() + fl_height()) / 2 - fl_descent());
        }
    }

    // toggles inside the find field
    draw_button(case_r_, T_CASE, opts_.match_case);
    draw_button(word_r_, T_WORD, opts_.whole_word);
    draw_button(regex_r_, T_REGEX, opts_.regex);
    {
        const Rect* rs[3] = {&case_r_, &word_r_, &regex_r_};
        const bool on[3] = {opts_.match_case, opts_.whole_word, opts_.regex};
        const Part ps[3] = {T_CASE, T_WORD, T_REGEX};
        const char* labels[3] = {"Aa", "ab", ".*"};
        for (int i = 0; i < 3; ++i) {
            fl_color(Theme::rgb(on[i] || hover_ == ps[i] ? fg : dim));
            fl_font(i == 2 ? FL_COURIER_BOLD : FL_HELVETICA_BOLD, i == 2 ? 14 : 12);
            fl_draw(labels[i], rs[i]->x, rs[i]->y, rs[i]->w, rs[i]->h, FL_ALIGN_CENTER);
        }
        // whole word: a bracket under "ab"
        fl_color(Theme::rgb(opts_.whole_word || hover_ == T_WORD ? fg : dim));
        const int by = word_r_.y + word_r_.h - 5;
        fl_line(word_r_.x + 4, by - 2, word_r_.x + 4, by);
        fl_line(word_r_.x + 4, by, word_r_.x + word_r_.w - 5, by);
        fl_line(word_r_.x + word_r_.w - 5, by - 2, word_r_.x + word_r_.w - 5, by);
    }

    // count
    fl_font(FL_HELVETICA, 12);
    fl_color(Theme::rgb(bad ? ColorMath::ensure_contrast(lerp(panel, ERROR_RED, 0.9), panel, 60) : dim));
    fl_draw(count.c_str(), count_r_.x, count_r_.y, count_r_.w, count_r_.h, FL_ALIGN_CENTER | FL_ALIGN_CLIP);

    // prev / next / close
    const bool can_go = !matches_.empty();
    const Part nav[3] = {PREV, NEXT, CLOSE};
    const Rect* nr[3] = {&prev_r_, &next_r_, &close_r_};
    for (int i = 0; i < 3; ++i) {
        const bool enabled = nav[i] == CLOSE || can_go;
        if (enabled) draw_button(*nr[i], nav[i], false);
        const int cx = nr[i]->x + nr[i]->w / 2, cy = nr[i]->y + nr[i]->h / 2;
        fl_color(Theme::rgb(enabled ? (hover_ == nav[i] ? fg : lerp(dim, fg, 0.5)) : lerp(panel, sc.text, 0.25)));
        fl_line_style(FL_SOLID, 2);
        if (nav[i] == PREV) { fl_line(cx - 4, cy + 2, cx, cy - 2); fl_line(cx, cy - 2, cx + 4, cy + 2); }
        else if (nav[i] == NEXT) { fl_line(cx - 4, cy - 2, cx, cy + 2); fl_line(cx, cy + 2, cx + 4, cy - 2); }
        else { fl_line(cx - 4, cy - 4, cx + 4, cy + 4); fl_line(cx - 4, cy + 4, cx + 4, cy - 4); }
        fl_line_style(FL_SOLID, 0);
    }

    // replace buttons
    if (replace_mode_) {
        const Part ps[3] = {REPLACE, REPLACE_ALL, REPLACE_FILES};
        const Rect* rs[3] = {&repl_r_, &repl_all_r_, &repl_files_r_};
        const char* labels[3] = {"Replace", "All", "All files"};
        for (int i = 0; i < 3; ++i) {
            const bool enabled = has_query() && (ps[i] == REPLACE_FILES || !matches_.empty());
            const unsigned bg = lerp(panel, sc.text, (hover_ == ps[i] && enabled) ? (pressed_ == ps[i] ? 0.26 : 0.17) : 0.09);
            fl_color(Theme::rgb(bg));
            fl_rectf(rs[i]->x, rs[i]->y, rs[i]->w, rs[i]->h);
            fl_color(Theme::rgb(lerp(panel, sc.text, 0.18)));
            fl_rect(rs[i]->x, rs[i]->y, rs[i]->w, rs[i]->h);
            fl_font(FL_HELVETICA, 12);
            fl_color(Theme::rgb(enabled ? fg : lerp(panel, sc.text, 0.35)));
            fl_draw(labels[i], rs[i]->x, rs[i]->y, rs[i]->w, rs[i]->h, FL_ALIGN_CENTER);
        }
    }
}
