#include "Palette.h"
#include "Theme.h"

#include <FL/fl_draw.H>
#include <algorithm>
#include <cstdlib>

namespace {

std::string basename_of(const std::string& p) {
    const size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}

std::string dirname_of(const std::string& p) {
    const size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? std::string() : p.substr(0, s);
}

bool scored_greater(const std::pair<int, int>& a, const std::pair<int, int>& b) {
    return a.first != b.first ? a.first > b.first : a.second < b.second;
}

const size_t MAX_RESULTS = 120;

}  // namespace

Palette::Palette()
    : Fl_Group(0, 0, 10, 10), selected_(0), top_(0), win_w_(800), win_h_(600), mode_(FILES) {
    box(FL_NO_BOX);
    input_ = new PaletteInput(0, 0, 10, 10);
    input_->box(FL_FLAT_BOX);
    input_->textsize(15);
    input_->textfont(FL_HELVETICA);
    input_->when(FL_WHEN_CHANGED);
    input_->callback(input_cb, this);
    input_->on_key = [this](int k, int s) { return key(k, s); };
    end();
    resizable(0);
    hide();
}

void Palette::input_cb(Fl_Widget*, void* data) { static_cast<Palette*>(data)->refresh(); }

void Palette::open(const std::string& text, int window_w, int window_h) {
    win_w_ = window_w;
    win_h_ = window_h;
    const ColorSchemes::Scheme& sc = Theme::scheme();
    input_->color(Theme::panel_bg());
    input_->textcolor(Theme::rgb(sc.text));
    input_->cursor_color(Theme::rgb(sc.cursor));
    input_->selection_color(Theme::selection());
    search_done_for_.clear();
    search_items_.clear();
    show();
    set_text(text);
    input_->take_focus();
}

void Palette::close() {
    if (!visible()) return;
    hide();
    Fl_Group* p = parent();
    if (p) p->redraw();
    if (hooks.closed) hooks.closed();
}

void Palette::set_text(const std::string& text) {
    input_->value(text.c_str());
    input_->position(static_cast<int>(text.size()));
    refresh();
}

bool Palette::key(int k, int state) {
    const bool ctrl = (state & FL_CTRL) != 0, shift = (state & FL_SHIFT) != 0;
    switch (k) {
        case FL_Escape: close(); return true;
        case FL_Down: move(1); return true;
        case FL_Up: move(-1); return true;
        case FL_Page_Down: move(MAX_ROWS - 1); return true;
        case FL_Page_Up: move(-(MAX_ROWS - 1)); return true;
        case FL_Enter:
        case FL_KP_Enter: accept(); return true;
        case FL_Tab: move(shift ? -1 : 1); return true;
        default: break;
    }
    if (ctrl) {
        if (k == 'p' || k == 'P') { set_text(shift ? ">" : ""); return true; }
        if (k == 'g' || k == 'G') { set_text(":"); return true; }
        if ((k == 'o' || k == 'O') && shift) { set_text("@"); return true; }
        if ((k == 'f' || k == 'F') && shift) { set_text("?"); return true; }
        if (k == 'w' || k == 'W' || k == 'q' || k == 'Q' || k == 'n' || k == 'N' || k == 's' || k == 'S') return true;   // not while open
    }
    return false;
}

int Palette::rows_shown() const {
    return std::max(1, std::min(static_cast<int>(items_.size()), static_cast<int>(MAX_ROWS)));
}

void Palette::relayout() {
    const int w = std::min(780, std::max(460, win_w_ * 6 / 10));
    const int h = INPUT_H + 1 + rows_shown() * ROW_H + 2 * PAD;
    const int x0 = (win_w_ - w) / 2, y0 = 30;
    resize(x0, y0, w, h);
    input_->resize(x0 + 14, y0 + 6, w - 28, INPUT_H - 12);
    if (parent()) parent()->redraw();
}

void Palette::keep_visible() {
    const int rows = rows_shown();
    if (selected_ < top_) top_ = selected_;
    if (selected_ >= top_ + rows) top_ = selected_ - rows + 1;
    top_ = std::max(0, std::min(top_, std::max(0, static_cast<int>(items_.size()) - rows)));
}

void Palette::move(int delta) {
    if (items_.empty()) return;
    const int n = static_cast<int>(items_.size());
    int s = selected_;
    if (std::abs(delta) == 1) {
        // wrap around, skipping messages
        for (int tries = 0; tries < n; ++tries) {
            s = ((s + delta) % n + n) % n;
            if (items_[static_cast<size_t>(s)].run) break;
        }
    } else {
        s = std::min(std::max(s + delta, 0), n - 1);
    }
    selected_ = s;
    keep_visible();
    redraw();
}

void Palette::add_file_item(std::vector<Item>& out, const std::string& path, const std::vector<int>& pos, const std::string& hint) {
    Item it;
    const std::string base = basename_of(path), dir = dirname_of(path);
    const int off = static_cast<int>(path.size() - base.size());
    it.title = base;
    it.detail = dir;
    it.hint = hint;
    for (size_t k = 0; k < pos.size(); ++k) {
        if (pos[k] >= off) it.title_pos.push_back(pos[k] - off);
        else it.detail_pos.push_back(pos[k]);
    }
    const std::string p = path;
    it.run = [this, p]() { if (hooks.open_file) hooks.open_file(p); };
    out.push_back(it);
}

void Palette::refresh() {
    const std::string text = input_->value() ? input_->value() : "";
    std::string query = text;
    mode_ = FILES;
    if (!text.empty()) {
        const char c = text[0];
        if (c == '>') { mode_ = COMMANDS; query = text.substr(1); }
        else if (c == ':') { mode_ = LINE; query = text.substr(1); }
        else if (c == '@') { mode_ = SYMBOLS; query = text.substr(1); }
        else if (c == '?') { mode_ = SEARCH; query = text.substr(1); }
    }
    // the first blank after the prefix is cosmetic
    while (!query.empty() && query[0] == ' ' && mode_ != SEARCH) query.erase(0, 1);
    if (mode_ == SEARCH && !query.empty() && query[0] == ' ') query.erase(0, 1);

    items_.clear();
    typedef std::vector<std::pair<int, int> > Scored;

    if (mode_ == FILES) {
        const std::vector<std::string> open = hooks.open_files ? hooks.open_files() : std::vector<std::string>();
        static const std::vector<std::string> none;
        const std::vector<std::string>& all = hooks.files ? hooks.files() : none;
        if (query.empty()) {
            for (size_t i = 0; i < open.size(); ++i) add_file_item(items_, open[i], std::vector<int>(), "open");
            for (size_t i = 0; i < all.size() && items_.size() < MAX_RESULTS; ++i) {
                if (std::find(open.begin(), open.end(), all[i]) != open.end()) continue;
                add_file_item(items_, all[i], std::vector<int>(), "");
            }
        } else {
            Scored scored;
            for (size_t i = 0; i < all.size(); ++i) {
                const int s = Fuzzy::score(query, all[i]);
                if (s >= 0) scored.push_back(std::make_pair(s + (std::find(open.begin(), open.end(), all[i]) != open.end() ? 15 : 0), static_cast<int>(i)));
            }
            const size_t keep = std::min(scored.size(), MAX_RESULTS);
            std::partial_sort(scored.begin(), scored.begin() + static_cast<long>(keep), scored.end(), scored_greater);
            for (size_t k = 0; k < keep; ++k) {
                std::vector<int> pos;
                const std::string& path = all[static_cast<size_t>(scored[k].second)];
                Fuzzy::score(query, path, &pos);
                add_file_item(items_, path, pos, std::find(open.begin(), open.end(), path) != open.end() ? "open" : "");
            }
        }
        if (items_.empty()) {
            Item m;
            m.title = query.empty() ? "No files in this folder" : "No files match \"" + query + "\"";
            items_.push_back(m);
        }
    } else if (mode_ == COMMANDS) {
        const std::vector<Command> cmds = hooks.commands ? hooks.commands() : std::vector<Command>();
        Scored scored;
        for (size_t i = 0; i < cmds.size(); ++i) {
            const int s = query.empty() ? 0 : Fuzzy::score(query, cmds[i].name);
            if (s >= 0) scored.push_back(std::make_pair(s, static_cast<int>(i)));
        }
        if (!query.empty()) std::stable_sort(scored.begin(), scored.end(), scored_greater);
        for (size_t k = 0; k < scored.size(); ++k) {
            const Command& c = cmds[static_cast<size_t>(scored[k].second)];
            Item it;
            it.title = c.name;
            it.hint = c.shortcut;
            if (!query.empty()) Fuzzy::score(query, c.name, &it.title_pos);
            it.run = c.run;
            items_.push_back(it);
        }
        if (items_.empty()) {
            Item m;
            m.title = "No commands match \"" + query + "\"";
            items_.push_back(m);
        }
    } else if (mode_ == LINE) {
        const int total = hooks.line_count ? hooks.line_count() : 0;
        int line = std::atoi(query.c_str()), col = 0;
        const size_t colon = query.find(':');
        if (colon != std::string::npos) col = std::atoi(query.c_str() + colon + 1);
        Item it;
        if (query.empty() || line < 1) {
            it.title = "Type a line number" + (total > 0 ? " between 1 and " + std::to_string(total) : std::string());
        } else {
            if (line > total) line = total;
            it.title = "Go to line " + std::to_string(line) + (col > 0 ? ", column " + std::to_string(col) : std::string());
            it.hint = "of " + std::to_string(total);
            it.run = [this, line, col]() { if (hooks.goto_line) hooks.goto_line(line, col); };
        }
        items_.push_back(it);
    } else if (mode_ == SYMBOLS) {
        const std::vector<Fuzzy::Symbol> syms = hooks.symbols ? hooks.symbols() : std::vector<Fuzzy::Symbol>();
        Scored scored;
        for (size_t i = 0; i < syms.size(); ++i) {
            const int s = query.empty() ? 0 : Fuzzy::score(query, syms[i].name);
            if (s >= 0) scored.push_back(std::make_pair(s, static_cast<int>(i)));
        }
        if (!query.empty()) std::stable_sort(scored.begin(), scored.end(), scored_greater);
        for (size_t k = 0; k < scored.size() && items_.size() < 400; ++k) {
            const Fuzzy::Symbol& s = syms[static_cast<size_t>(scored[k].second)];
            Item it;
            it.title = s.name;
            it.detail = s.kind;
            it.hint = "line " + std::to_string(s.line + 1);
            if (!query.empty()) Fuzzy::score(query, s.name, &it.title_pos);
            const int ln = s.line + 1;
            it.run = [this, ln]() { if (hooks.goto_line) hooks.goto_line(ln, 0); };
            items_.push_back(it);
        }
        if (items_.empty()) {
            Item m;
            m.title = syms.empty() ? "No symbols found in this file (the scan is approximate)" : "No symbols match \"" + query + "\"";
            items_.push_back(m);
        }
    } else {   // SEARCH
        if (query.empty()) {
            Item m;
            m.title = "Type the text to find in " + (hooks.root_label.empty() ? std::string("this folder") : hooks.root_label) + ", then press Enter";
            items_.push_back(m);
        } else if (query == search_done_for_) {
            items_ = search_items_;
            if (items_.empty()) {
                Item m;
                m.title = "No results for \"" + query + "\"";
                items_.push_back(m);
            }
            if (!search_note_.empty()) {
                Item m;
                m.title = search_note_;
                items_.insert(items_.begin(), m);
            }
        } else {
            Item m;
            m.title = "Press Enter to search for \"" + query + "\" in " + (hooks.root_label.empty() ? std::string("this folder") : hooks.root_label);
            m.run = [this]() {};   // selectable, handled in accept()
            items_.push_back(m);
        }
    }

    selected_ = 0;
    while (selected_ < static_cast<int>(items_.size()) - 1 && !items_[static_cast<size_t>(selected_)].run) ++selected_;
    top_ = 0;
    relayout();
    redraw();
}

void Palette::accept() {
    if (items_.empty() || selected_ < 0 || selected_ >= static_cast<int>(items_.size())) return;
    const std::string text = input_->value() ? input_->value() : "";
    if (mode_ == SEARCH) {
        std::string q = text.substr(1);
        if (!q.empty() && q[0] == ' ') q.erase(0, 1);
        if (!q.empty() && q != search_done_for_) {
            // run the search now; the results replace the list
            search_items_.clear();
            search_note_.clear();
            if (hooks.search) {
                const ProjectIndex::SearchResult r = hooks.search(q);
                for (size_t i = 0; i < r.hits.size(); ++i) {
                    Item it;
                    it.title = r.hits[i].text.empty() ? "(blank line)" : r.hits[i].text;
                    it.detail = r.hits[i].path + ":" + std::to_string(r.hits[i].line);
                    const std::string path = r.hits[i].path;
                    const int line = r.hits[i].line;
                    it.run = [this, path, line]() { if (hooks.open_at) hooks.open_at(path, line); };
                    search_items_.push_back(it);
                }
                search_note_ = std::to_string(r.hits.size()) + (r.truncated ? "+" : "") + " results in " + std::to_string(r.files_searched) +
                               " files" + (r.truncated ? " (stopped early: refine the search)" : "");
            }
            search_done_for_ = q;
            refresh();
            // skip the summary line
            for (size_t i = 0; i < items_.size(); ++i)
                if (items_[i].run) { selected_ = static_cast<int>(i); break; }
            keep_visible();
            redraw();
            return;
        }
    }
    const Item it = items_[static_cast<size_t>(selected_)];
    if (!it.run) return;
    close();
    it.run();
}

int Palette::row_at(int ex, int ey) const {
    const int ly = y() + INPUT_H + 1 + PAD;
    if (ex < x() || ex >= x() + w() || ey < ly || ey >= ly + rows_shown() * ROW_H) return -1;
    const int row = top_ + (ey - ly) / ROW_H;
    return row < static_cast<int>(items_.size()) ? row : -1;
}

int Palette::handle(int event) {
    switch (event) {
        case FL_PUSH:
            if (!Fl::event_inside(this)) { close(); return 1; }
            if (Fl::event_y() >= y() + INPUT_H) {
                const int row = row_at(Fl::event_x(), Fl::event_y());
                if (row >= 0 && items_[static_cast<size_t>(row)].run) { selected_ = row; accept(); }
                return 1;
            }
            break;
        case FL_MOUSEWHEEL:
            if (Fl::event_inside(this)) {
                const int rows = rows_shown();
                top_ = std::max(0, std::min(top_ + Fl::event_dy(), std::max(0, static_cast<int>(items_.size()) - rows)));
                redraw();
                return 1;
            }
            break;
        default:
            break;
    }
    return Fl_Group::handle(event);
}

void Palette::draw_marked(const std::string& text, const std::vector<int>& pos, int x0, int y0, int max_x, unsigned fg,
                          unsigned hi, int size, bool bold_title) {
    std::vector<char> mark(text.size(), 0);
    for (size_t k = 0; k < pos.size(); ++k)
        if (pos[k] >= 0 && static_cast<size_t>(pos[k]) < text.size()) mark[static_cast<size_t>(pos[k])] = 1;
    size_t i = 0;
    int cx = x0;
    fl_push_clip(x0, y0 - size - 4, std::max(0, max_x - x0), size * 2 + 8);
    while (i < text.size() && cx < max_x) {
        size_t j = i;
        while (j < text.size() && mark[j] == mark[i]) ++j;
        const bool m = mark[i] != 0;
        fl_font(m ? FL_HELVETICA_BOLD : (bold_title ? FL_HELVETICA : FL_HELVETICA), size);
        fl_color(Theme::rgb(m ? hi : fg));
        fl_draw(text.c_str() + i, static_cast<int>(j - i), cx, y0);
        cx += static_cast<int>(fl_width(text.c_str() + i, static_cast<int>(j - i)));
        i = j;
    }
    fl_pop_clip();
}

void Palette::draw() {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    const unsigned dim = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, 0.60), panel);

    // frame and soft shadow
    fl_color(Theme::rgb(ColorMath::blend(sc.bg, 0x000000, 0.45)));
    fl_rect(x() - 2, y() - 1, w() + 4, h() + 4);
    fl_color(Theme::rgb(ColorMath::blend(sc.bg, 0x000000, 0.30)));
    fl_rect(x() - 1, y(), w() + 2, h() + 2);
    fl_color(Theme::rgb(panel));
    fl_rectf(x(), y(), w(), h());
    fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.25)));
    fl_rect(x(), y(), w(), h());
    fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.16)));
    fl_rectf(x() + 1, y() + INPUT_H, w() - 2, 1);

    draw_child(*input_);
    if (!input_->value() || !*input_->value()) {
        fl_font(FL_HELVETICA, 15);
        fl_color(Theme::rgb(dim));
        fl_draw("Go to file...    > commands    : line    @ symbol    ? search in files", input_->x() + 3,
                input_->y() + (input_->h() + fl_height()) / 2 - fl_descent());
    }

    const int rows = rows_shown();
    const int ly = y() + INPUT_H + 1 + PAD;
    fl_push_clip(x() + 1, ly, w() - 2, rows * ROW_H);
    for (int r = 0; r < rows; ++r) {
        const int idx = top_ + r;
        if (idx >= static_cast<int>(items_.size())) break;
        const Item& it = items_[static_cast<size_t>(idx)];
        const int ry = ly + r * ROW_H;
        const bool sel = (idx == selected_) && it.run;
        unsigned row_bg = panel;
        if (sel) {
            row_bg = sc.selection;
            fl_color(Theme::rgb(row_bg));
            fl_rectf(x() + 4, ry, w() - 8, ROW_H);
        }
        const unsigned tf = it.run ? ColorMath::ensure_contrast(sc.text, row_bg) : ColorMath::ensure_contrast(dim, row_bg);
        const unsigned df = ColorMath::ensure_contrast(ColorMath::blend(row_bg, sc.text, 0.58), row_bg);
        const unsigned hi = ColorMath::ensure_contrast(sc.cursor, row_bg);
        const int base = ry + (ROW_H + 14) / 2 - 3;

        // right-aligned hint
        int right = x() + w() - 16;
        if (!it.hint.empty()) {
            fl_font(FL_HELVETICA, 12);
            const int hw = static_cast<int>(fl_width(it.hint.c_str()));
            fl_color(Theme::rgb(df));
            fl_draw(it.hint.c_str(), right - hw, base);
            right -= hw + 14;
        }
        const int tx = x() + 18;
        draw_marked(it.title, it.title_pos, tx, base, right, tf, hi, 14, false);
        if (!it.detail.empty()) {
            fl_font(FL_HELVETICA, 14);
            const int tw = static_cast<int>(fl_width(it.title.c_str()));
            draw_marked(it.detail, it.detail_pos, tx + tw + 12, base, right, df, hi, 12, false);
        }
    }
    fl_pop_clip();

    if (static_cast<int>(items_.size()) > rows) {   // scroll hint
        const int tl = ly, th = rows * ROW_H;
        const int bar_h = std::max(16, th * rows / static_cast<int>(items_.size()));
        const int bar_y = tl + (th - bar_h) * top_ / std::max(1, static_cast<int>(items_.size()) - rows);
        fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.25)));
        fl_rectf(x() + w() - 6, bar_y, 3, bar_h);
    }
}
