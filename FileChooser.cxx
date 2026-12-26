#include "FileChooser.h"
#include "ChooserLogic.h"
#include "FlatLook.h"
#include "Theme.h"

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Window.H>
#include <FL/filename.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace ChooserLogic;

namespace FileChooser {
namespace {

bool g_active = false;
Fl_Widget* g_overlay = nullptr;

const int ROW_H = 30, HEADER_H = 26, TITLE_H = 44, TOOL_H = 40, FOOT_H = 78, PLACES_W = 150, PAD = 14;
const int SIZE_W = 84, DATE_W = 138, SB_W = 12;
const unsigned ERROR_RED = 0xE5534B;
const int ROW_INSET = 6, NAME_X = ROW_INSET + 9 + 16 + 9;   // pill inset, then icon, then the name

unsigned lerp(unsigned a, unsigned b, double t) { return ColorMath::blend(a, b, t); }

class DialogInput : public Fl_Input {
public:
    std::function<bool(int key, int state)> on_key;
    DialogInput() : Fl_Input(0, 0, 10, 10) {}
    int handle(int event) override {
        if (event == FL_KEYBOARD && on_key && on_key(Fl::event_key(), Fl::event_state())) return 1;
        return Fl_Input::handle(event);
    }
};

std::string home_dir() {
#ifdef _WIN32
    const char* h = std::getenv("USERPROFILE");
#else
    const char* h = std::getenv("HOME");
#endif
    return h ? normalize(h) : std::string("/");
}

bool is_dir(const std::string& p) { return fl_filename_isdir(p.c_str()) != 0; }
bool exists(const std::string& p) { struct stat st; return ::stat(p.c_str(), &st) == 0; }

std::string with_slash(std::string d) { if (d.empty() || d[d.size() - 1] != '/') d += '/'; return d; }

struct Place { std::string label, path; };

class Overlay : public Fl_Group {
public:
    Overlay(Mode mode, const std::string& title, const std::string& dir, const std::string& name);
    void start();
    bool finished() const { return done_; }
    bool accepted() const { return accepted_; }
    const std::vector<std::string>& result() const { return result_; }

    void resize(int X, int Y, int W, int H) override { Fl_Widget::resize(X, Y, W, H); layout(); }
    int handle(int event) override;

protected:
    void draw() override;

private:
    enum Part { NONE, CLOSE, UP, HIDDEN, KIND, CANCEL, OK, H_NAME, H_SIZE, H_DATE, PLACE0 = 100 };
    struct Rect { int x, y, w, h; Rect(int x_ = 0, int y_ = 0, int w_ = 0, int h_ = 0) : x(x_), y(y_), w(w_), h(h_) {} bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; } };

    Mode mode_;
    std::string title_, cwd_, message_, home_;
    bool message_bad_ = false;
    std::vector<Entry> entries_;      // entries_[0] is ".." unless at the root
    std::vector<int> view_;           // what is shown: indices into entries_
    std::set<std::string> selected_;
    int cursor_ = -1, anchor_ = -1;   // view indices
    int scroll_ = 0;                  // pixels
    SortKey sort_key_ = BY_NAME;
    #if defined(_WIN32) || defined(__APPLE__)
    bool show_hidden_ = false;
#else
    bool show_hidden_ = true;   // Linux: dot files and folders are shown from the start (the Hidden chip or Ctrl+H hides them)
#endif
    bool sort_asc_ = true, text_only_ = true;
    bool confirm_replace_ = false;
    bool done_ = false, accepted_ = false;
    std::vector<std::string> result_;
    std::vector<Place> places_;
    int hover_ = NONE, hover_row_ = -1, pressed_ = NONE;

    DialogInput* path_in_;
    DialogInput* name_in_;
    FlatLook::SlimScrollbar* sb_;

    Rect dlg_, tool_up_, path_r_, hidden_r_, kind_r_, places_r_, header_r_, list_r_, name_r_, cancel_r_, ok_r_, close_r_;

    void layout();
    void load_dir();
    void refilter();
    bool navigate(const std::string& dir);
    void go_up() { navigate(parent_dir(cwd_)); }
    void accept();
    void finish(bool ok) { accepted_ = ok; done_ = true; }
    void say(const std::string& m, bool bad = false) { message_ = m; message_bad_ = bad; redraw(); }
    void move_cursor(int delta);
    void select_only(int vi);
    void select_range(int a, int b);
    void ensure_visible();
    void sync_scroll();
    void set_scroll(int px);
    void click_row(int vi);
    int row_at(int ey) const;
    Part part_at(int ex, int ey) const;
    void activate(Part p);
    void set_sort(SortKey k);
    bool name_key(int key, int state);
    bool path_key(int key, int state);
    std::string primary_label() const;
    void draw_button(const Rect& r, const char* label, bool primary, bool hot, bool down);
    static void name_cb(Fl_Widget*, void* d) { Overlay* o = static_cast<Overlay*>(d); o->confirm_replace_ = false; o->say(""); o->refilter(); }
    static void sb_cb(Fl_Widget*, void* d) { Overlay* o = static_cast<Overlay*>(d); o->scroll_ = static_cast<int>(o->sb_->value()); o->redraw(); }
};

Overlay::Overlay(Mode mode, const std::string& title, const std::string& dir, const std::string& name)
    : Fl_Group(0, 0, 100, 100), mode_(mode), title_(title), home_(home_dir()) {
    box(FL_NO_BOX);
    path_in_ = new DialogInput();
    name_in_ = new DialogInput();
    sb_ = new FlatLook::SlimScrollbar(0, 0, SB_W, 10);
    end();
    DialogInput* ins[2] = {path_in_, name_in_};
    for (int i = 0; i < 2; ++i) {
        ins[i]->box(FL_FLAT_BOX);
        ins[i]->textsize(13);
        ins[i]->textfont(FL_HELVETICA);
    }
    name_in_->when(FL_WHEN_CHANGED);
    name_in_->callback(name_cb, this);
    path_in_->when(FL_WHEN_NEVER);
    name_in_->on_key = [this](int k, int s) { return name_key(k, s); };
    path_in_->on_key = [this](int k, int s) { return path_key(k, s); };
    sb_->callback(sb_cb, this);
    sb_->linesize(ROW_H);

    // places
    const std::string h = with_slash(home_);
    std::vector<Place> cand;
    if (!dir.empty()) {
        std::string d = with_slash(normalize(dir));
        cand.push_back(Place{"Project", d});
    }
    cand.push_back(Place{"Home", h});
    cand.push_back(Place{"Desktop", h + "Desktop/"});
    cand.push_back(Place{"Documents", h + "Documents/"});
    cand.push_back(Place{"Downloads", h + "Downloads/"});
#ifdef _WIN32
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i)
        if (drives & (1u << i)) { std::string d(1, static_cast<char>('A' + i)); cand.push_back(Place{d + ":", d + ":/"}); }
#else
#ifndef __APPLE__
    {   // the folders bookmarked in GTK file managers and dialogs (Files, Thunar, ...)
        const char* xdg = std::getenv("XDG_CONFIG_HOME");
        const std::string config = (xdg && *xdg) ? std::string(xdg) : home_ + "/.config";
        const std::string files[2] = {config + "/gtk-3.0/bookmarks", h + ".gtk-bookmarks"};
        std::string content;
        for (int f = 0; f < 2 && content.empty(); ++f) {
            std::ifstream in(files[f].c_str(), std::ios::binary);
            if (in.is_open()) content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        const std::vector<Bookmark> marks = parse_gtk_bookmarks(content);
        int added = 0;
        for (size_t i = 0; i < marks.size() && added < 12; ++i) {
            const std::string p = with_slash(marks[i].path);
            bool known = false;
            for (size_t k = 0; k < cand.size(); ++k) if (cand[k].path == p) known = true;   // already in the list above
            if (known || !is_dir(p)) continue;
            cand.push_back(Place{marks[i].label, p});
            ++added;
        }
    }
#endif
    cand.push_back(Place{"Computer", "/"});
#endif
    for (size_t i = 0; i < cand.size(); ++i) if (is_dir(cand[i].path)) places_.push_back(cand[i]);

    cwd_ = with_slash(normalize(is_dir(dir) ? dir : home_));
    if (mode_ == SAVE_FILE) name_in_->value(name.c_str());
}

void Overlay::start() {
    layout();
    load_dir();
    refilter();
    path_in_->value(cwd_.c_str());
    name_in_->take_focus();
    if (mode_ == SAVE_FILE) {   // everything up to the extension is selected, to type a new name at once
        const std::string v = name_in_->value();
        const size_t dot = v.rfind('.');
        name_in_->position(dot == std::string::npos || dot == 0 ? static_cast<int>(v.size()) : static_cast<int>(dot), 0);
    }
}

// ---------------------------------------------------------------------------
// layout and data
// ---------------------------------------------------------------------------

void Overlay::layout() {
    const int dw = std::max(520, std::min(800, w() - 60)), dh = std::max(380, std::min(560, h() - 60));
    dlg_ = Rect((w() - dw) / 2, std::max(10, (h() - dh) / 2), dw, dh);
    close_r_ = Rect(dlg_.x + dlg_.w - 40, dlg_.y + 8, 30, 30);
    const int ty = dlg_.y + TITLE_H;
    tool_up_ = Rect(dlg_.x + PAD, ty + 6, 30, 28);
    kind_r_ = Rect(dlg_.x + dlg_.w - PAD - 96, ty + 6, 96, 28);
    hidden_r_ = Rect(kind_r_.x - 6 - 66, ty + 6, 66, 28);
    path_r_ = Rect(tool_up_.x + 36, ty + 6, hidden_r_.x - 8 - (tool_up_.x + 36), 28);
    path_in_->resize(path_r_.x + 4, path_r_.y + 4, path_r_.w - 8, 20);

    const int by = ty + TOOL_H;
    const int body_h = dlg_.h - TITLE_H - TOOL_H - FOOT_H;
    places_r_ = Rect(dlg_.x, by, PLACES_W, body_h);
    const int lx = dlg_.x + PLACES_W;
    header_r_ = Rect(lx, by, dlg_.w - PLACES_W, HEADER_H);
    list_r_ = Rect(lx, by + HEADER_H, dlg_.w - PLACES_W - SB_W, body_h - HEADER_H);
    sb_->resize(list_r_.x + list_r_.w, list_r_.y, SB_W, list_r_.h);

    const int fy = dlg_.y + dlg_.h - FOOT_H;
    name_r_ = Rect(dlg_.x + PAD, fy + 30, dlg_.w - 3 * PAD - 190, 30);
    name_in_->resize(name_r_.x + 4, name_r_.y + 5, name_r_.w - 8, 20);
    cancel_r_ = Rect(name_r_.x + name_r_.w + PAD, fy + 30, 80, 30);
    ok_r_ = Rect(cancel_r_.x + cancel_r_.w + 8, fy + 30, 0, 30);
    ok_r_.w = dlg_.x + dlg_.w - PAD - ok_r_.x;
    sync_scroll();
}

void Overlay::load_dir() {
    entries_.clear();
    dirent** list = nullptr;
    const int n = fl_filename_list(cwd_.c_str(), &list, fl_alphasort);
    if (parent_dir(cwd_) != cwd_) { Entry up; up.name = ".."; up.is_dir = true; entries_.push_back(up); }
    for (int i = 0; i < n; ++i) {
        std::string nm = list[i]->d_name;
        const bool dir_flag = !nm.empty() && nm[nm.size() - 1] == '/';
        if (dir_flag) nm.erase(nm.size() - 1);
        if (nm.empty() || nm == "." || nm == "..") continue;
        Entry e;
        e.name = nm;
        e.is_dir = dir_flag;
        if (n <= 6000) {
            struct stat st;
            if (::stat((cwd_ + nm).c_str(), &st) == 0) {
                e.size = static_cast<long long>(st.st_size);
                e.mtime = static_cast<long long>(st.st_mtime);
                if (!e.is_dir && S_ISDIR(st.st_mode)) e.is_dir = true;
            }
        }
        entries_.push_back(e);
    }
    if (list) { for (int i = 0; i < n; ++i) free(list[i]); free(list); }
    sort_entries(entries_, sort_key_, sort_asc_);
}

void Overlay::refilter() {
    const std::string filter = (mode_ == OPEN_FILES && !looks_like_path(name_in_->value())) ? name_in_->value() : "";
    std::set<std::string> keep = selected_;
    view_.clear();
    for (size_t i = 0; i < entries_.size(); ++i) {
        const Entry& e = entries_[i];
        if (e.name == "..") { if (filter.empty()) view_.push_back(static_cast<int>(i)); continue; }
        if (!show_hidden_ && e.name[0] == '.') continue;
        if (text_only_ && !e.is_dir && is_binary_name(e.name)) continue;
        if (!matches_filter(e.name, filter)) continue;
        view_.push_back(static_cast<int>(i));
    }
    selected_.clear();
    cursor_ = -1;
    if (!filter.empty()) {                       // Enter should open the first hit
        for (size_t v = 0; v < view_.size(); ++v) if (entries_[static_cast<size_t>(view_[v])].name != "..") { select_only(static_cast<int>(v)); break; }
    } else {
        for (size_t v = 0; v < view_.size(); ++v)
            if (keep.count(entries_[static_cast<size_t>(view_[v])].name)) { selected_.insert(entries_[static_cast<size_t>(view_[v])].name); cursor_ = static_cast<int>(v); }
    }
    sync_scroll();
    redraw();
}

bool Overlay::navigate(const std::string& dir) {
    const std::string d = with_slash(normalize(dir));
    if (!is_dir(d)) { say("Not a folder: " + d, true); return false; }
    dirent** probe = nullptr;
    const int n = fl_filename_list(d.c_str(), &probe, nullptr);
    if (probe) { for (int i = 0; i < n; ++i) free(probe[i]); free(probe); }
    if (n < 0) { say("Cannot open " + d, true); return false; }
    cwd_ = d;
    path_in_->value(cwd_.c_str());
    selected_.clear();
    cursor_ = anchor_ = -1;
    scroll_ = 0;
    confirm_replace_ = false;
    if (mode_ == OPEN_FILES) name_in_->value("");
    load_dir();
    refilter();
    say("");
    return true;
}

// ---------------------------------------------------------------------------
// selection and scrolling
// ---------------------------------------------------------------------------

void Overlay::sync_scroll() {
    const int total = static_cast<int>(view_.size()) * ROW_H;
    const int maxs = std::max(0, total - list_r_.h);
    scroll_ = std::max(0, std::min(scroll_, maxs));
    sb_->scrollvalue(scroll_, std::max(1, list_r_.h), 0, std::max(total, list_r_.h));
    if (total > list_r_.h) sb_->show(); else sb_->hide();
}

void Overlay::set_scroll(int px) { scroll_ = px; sync_scroll(); redraw(); }

void Overlay::ensure_visible() {
    if (cursor_ < 0) return;
    const int top = cursor_ * ROW_H, bottom = top + ROW_H;
    if (top < scroll_) scroll_ = top;
    else if (bottom > scroll_ + list_r_.h) scroll_ = bottom - list_r_.h;
    sync_scroll();
}

void Overlay::select_only(int vi) {
    selected_.clear();
    if (vi >= 0 && vi < static_cast<int>(view_.size())) {
        const Entry& e = entries_[static_cast<size_t>(view_[static_cast<size_t>(vi)])];
        selected_.insert(e.name);
        if (mode_ == SAVE_FILE && !e.is_dir) name_in_->value(e.name.c_str());
    }
    cursor_ = anchor_ = vi;
}

void Overlay::select_range(int a, int b) {
    selected_.clear();
    for (int v = std::min(a, b); v <= std::max(a, b); ++v)
        if (v >= 0 && v < static_cast<int>(view_.size())) {
            const Entry& e = entries_[static_cast<size_t>(view_[static_cast<size_t>(v)])];
            if (e.name != "..") selected_.insert(e.name);
        }
    cursor_ = b;
}

void Overlay::move_cursor(int delta) {
    if (view_.empty()) return;
    int c = cursor_ < 0 ? (delta > 0 ? 0 : static_cast<int>(view_.size()) - 1) : cursor_ + delta;
    c = std::max(0, std::min(static_cast<int>(view_.size()) - 1, c));
    select_only(c);
    ensure_visible();
    confirm_replace_ = false;
    redraw();
}

int Overlay::row_at(int ey) const {
    if (ey < list_r_.y || ey >= list_r_.y + list_r_.h) return -1;
    const int r = (ey - list_r_.y + scroll_) / ROW_H;
    return r < static_cast<int>(view_.size()) ? r : -1;
}

void Overlay::click_row(int vi) {
    const Entry& e = entries_[static_cast<size_t>(view_[static_cast<size_t>(vi)])];
    const bool ctrl = (Fl::event_state() & FL_CTRL) != 0, shift = (Fl::event_state() & FL_SHIFT) != 0;
    if (mode_ == OPEN_FILES && ctrl && e.name != "..") {
        if (selected_.count(e.name)) selected_.erase(e.name); else selected_.insert(e.name);
        cursor_ = anchor_ = vi;
    } else if (mode_ == OPEN_FILES && shift && anchor_ >= 0) {
        select_range(anchor_, vi);
    } else {
        select_only(vi);
    }
    confirm_replace_ = false;
    ensure_visible();
    redraw();
}

void Overlay::set_sort(SortKey k) {
    if (sort_key_ == k) sort_asc_ = !sort_asc_;
    else { sort_key_ = k; sort_asc_ = (k == BY_NAME); }
    const std::set<std::string> keep = selected_;
    sort_entries(entries_, sort_key_, sort_asc_);
    refilter();
    selected_ = keep;
    for (size_t v = 0; v < view_.size(); ++v) if (keep.count(entries_[static_cast<size_t>(view_[v])].name)) cursor_ = static_cast<int>(v);
    redraw();
}

// ---------------------------------------------------------------------------
// accepting
// ---------------------------------------------------------------------------

std::string Overlay::primary_label() const {
    if (mode_ == SAVE_FILE) return confirm_replace_ ? "Replace" : "Save";
    int files = 0;
    for (std::set<std::string>::const_iterator it = selected_.begin(); it != selected_.end(); ++it)
        for (size_t i = 0; i < entries_.size(); ++i) if (entries_[i].name == *it && !entries_[i].is_dir) ++files;
    return files > 1 ? "Open " + std::to_string(files) : "Open";
}

void Overlay::accept() {
    const std::string text = name_in_->value();
    if (mode_ == OPEN_FILES) {
        if (looks_like_path(text)) {
            const std::string t = resolve(cwd_, text, home_);
            if (is_dir(t)) { navigate(t); name_in_->value(""); refilter(); return; }
            if (exists(t)) { result_.push_back(t); finish(true); return; }
            say("No such file or folder", true);
            return;
        }
        if (selected_.empty()) { say(text.empty() ? "Choose a file" : "No file matches \"" + text + "\"", true); return; }
        std::vector<std::string> files;
        std::string only_dir;
        for (std::set<std::string>::const_iterator it = selected_.begin(); it != selected_.end(); ++it)
            for (size_t i = 0; i < entries_.size(); ++i)
                if (entries_[i].name == *it) { if (entries_[i].is_dir) only_dir = entries_[i].name; else files.push_back(cwd_ + entries_[i].name); }
        if (files.empty()) { if (!only_dir.empty()) navigate(cwd_ + only_dir); return; }
        result_ = files;
        finish(true);
        return;
    }
    // save
    if (text.empty()) { say("Type a file name", true); return; }
    std::string target = looks_like_path(text) ? resolve(cwd_, text, home_) : cwd_ + text;
    if (is_dir(target)) { navigate(target); name_in_->value(""); return; }
    if (!text.empty() && text[text.size() - 1] == '/') { say("Not a file name", true); return; }
    if (exists(target) && !confirm_replace_) {
        confirm_replace_ = true;
        say("\"" + text + "\" exists. Press Enter again to replace it.", true);
        return;
    }
    result_.push_back(target);
    finish(true);
}

bool Overlay::name_key(int key, int state) {
    const bool ctrl = (state & FL_CTRL) != 0, alt = (state & FL_ALT) != 0;
    if (alt && key == FL_Up) { go_up(); return true; }
    switch (key) {
        case FL_Escape: finish(false); return true;
        case FL_Enter: case FL_KP_Enter: accept(); return true;
        case FL_Up: move_cursor(-1); return true;
        case FL_Down: move_cursor(1); return true;
        case FL_Page_Up: move_cursor(-std::max(1, list_r_.h / ROW_H - 1)); return true;
        case FL_Page_Down: move_cursor(std::max(1, list_r_.h / ROW_H - 1)); return true;
        case FL_Tab: return true;
        case FL_BackSpace:
            if (name_in_->size() == 0) { go_up(); return true; }
            return false;
        default: break;
    }
    if (ctrl && (key == 'h' || key == 'H')) { show_hidden_ = !show_hidden_; refilter(); return true; }
    if (ctrl && (key == 'l' || key == 'L')) { path_in_->take_focus(); path_in_->position(path_in_->size(), 0); return true; }
    if (ctrl && (key == 'a' || key == 'A') && name_in_->size() == 0 && mode_ == OPEN_FILES) {
        select_range(0, static_cast<int>(view_.size()) - 1);
        redraw();
        return true;
    }
    return false;
}

bool Overlay::path_key(int key, int state) {
    const bool ctrl = (state & FL_CTRL) != 0;
    if (key == FL_Escape) { path_in_->value(cwd_.c_str()); name_in_->take_focus(); return true; }
    if (key == FL_Enter || key == FL_KP_Enter) {
        const std::string t = resolve(cwd_, path_in_->value(), home_);
        if (is_dir(t)) { navigate(t); name_in_->take_focus(); }
        else if (mode_ == OPEN_FILES && exists(t)) { result_.push_back(t); finish(true); }
        else say("No such folder", true);
        return true;
    }
    if (key == FL_Tab) { name_in_->take_focus(); return true; }
    if (ctrl && (key == 'h' || key == 'H')) return true;     // not backspace here
    return false;
}

// ---------------------------------------------------------------------------
// mouse
// ---------------------------------------------------------------------------

Overlay::Part Overlay::part_at(int ex, int ey) const {
    if (close_r_.has(ex, ey)) return CLOSE;
    if (tool_up_.has(ex, ey)) return UP;
    if (hidden_r_.has(ex, ey)) return HIDDEN;
    if (kind_r_.has(ex, ey)) return KIND;
    if (cancel_r_.has(ex, ey)) return CANCEL;
    if (ok_r_.has(ex, ey)) return OK;
    if (header_r_.has(ex, ey)) {
        const int sx = header_r_.x + header_r_.w - SB_W - DATE_W - SIZE_W;
        if (ex >= header_r_.x + header_r_.w - SB_W - DATE_W) return H_DATE;
        return ex >= sx ? H_SIZE : H_NAME;
    }
    if (places_r_.has(ex, ey)) {
        const int i = (ey - places_r_.y - 8) / 30;
        if (ey >= places_r_.y + 8 && i >= 0 && i < static_cast<int>(places_.size())) return static_cast<Part>(PLACE0 + i);
    }
    return NONE;
}

void Overlay::activate(Part p) {
    switch (p) {
        case CLOSE: case CANCEL: finish(false); break;
        case UP: go_up(); break;
        case HIDDEN: show_hidden_ = !show_hidden_; refilter(); break;
        case KIND: text_only_ = !text_only_; refilter(); break;
        case OK: accept(); break;
        case H_NAME: set_sort(BY_NAME); break;
        case H_SIZE: set_sort(BY_SIZE); break;
        case H_DATE: set_sort(BY_DATE); break;
        default:
            if (p >= PLACE0 && p < PLACE0 + static_cast<int>(places_.size())) navigate(places_[static_cast<size_t>(p - PLACE0)].path);
            break;
    }
}

int Overlay::handle(int event) {
    switch (event) {
        case FL_ENTER:
        case FL_MOVE: {
            const int h = part_at(Fl::event_x(), Fl::event_y());
            const int r = row_at(Fl::event_y());
            const int rr = list_r_.has(Fl::event_x(), Fl::event_y()) ? r : -1;
            if (h != hover_ || rr != hover_row_) { hover_ = h; hover_row_ = rr; redraw(); }
            Fl_Group::handle(event);
            if (window()) window()->cursor(rr >= 0 && mode_ == OPEN_FILES ? FL_CURSOR_HAND : FL_CURSOR_DEFAULT);
            return 1;
        }
        case FL_LEAVE:
            hover_ = NONE; hover_row_ = -1; redraw();
            if (window()) window()->cursor(FL_CURSOR_DEFAULT);
            return Fl_Group::handle(event);
        case FL_PUSH: {
            const int ex = Fl::event_x(), ey = Fl::event_y();
            if (Fl_Group::handle(event)) return 1;      // the inputs and the scrollbar
            if (!dlg_.has(ex, ey)) return 1;
            const Part p = part_at(ex, ey);
            if (p != NONE) { pressed_ = p; redraw(); return 1; }
            if (list_r_.has(ex, ey)) {
                const int vi = row_at(ey);
                if (vi >= 0) {
                    click_row(vi);
                    const bool plain = !(Fl::event_state() & (FL_CTRL | FL_SHIFT));
                    // opening: one click is enough (Ctrl / Shift-click still build a selection);
                    // saving: a click picks the name, a double-click saves
                    if (Fl::event_button() == FL_LEFT_MOUSE &&
                        ((mode_ == OPEN_FILES && plain) || (mode_ == SAVE_FILE && Fl::event_clicks() > 0)))
                        accept();
                }
            }
            if (!path_r_.has(ex, ey)) name_in_->take_focus();
            return 1;
        }
        case FL_DRAG:
            if (Fl::pushed() != this) return Fl_Group::handle(event);
            return 1;
        case FL_RELEASE:
            if (pressed_ != NONE) {
                const int p = pressed_;
                pressed_ = NONE;
                redraw();
                if (part_at(Fl::event_x(), Fl::event_y()) == p) activate(static_cast<Part>(p));
                return 1;
            }
            return Fl_Group::handle(event);
        case FL_MOUSEWHEEL:
            set_scroll(scroll_ + Fl::event_dy() * ROW_H * 3);
            return 1;
        case FL_KEYBOARD:
            if (Fl::event_key() == FL_Escape) { finish(false); return 1; }
            Fl_Group::handle(event);
            return 1;     // nothing may reach the editor behind the dialog
        case FL_SHORTCUT:
            return 1;
        default:
            break;
    }
    return Fl_Group::handle(event);
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------

void Overlay::draw_button(const Rect& r, const char* label, bool primary, bool hot, bool down) {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    unsigned bg, fg, border;
    if (primary) {
        bg = lerp(panel, sc.blue, down ? 0.80 : (hot ? 0.72 : 0.62));
        border = lerp(panel, sc.blue, 0.9);
        fg = ColorMath::ensure_contrast(sc.text, bg, 140);
    } else {
        bg = lerp(panel, sc.text, down ? 0.20 : (hot ? 0.14 : 0.08));
        border = lerp(panel, sc.text, 0.20);
        fg = ColorMath::ensure_contrast(sc.text, bg);
    }
    fl_color(Theme::rgb(bg));
    fl_rectf(r.x, r.y, r.w, r.h);
    fl_color(Theme::rgb(border));
    fl_rect(r.x, r.y, r.w, r.h);
    fl_font(FL_HELVETICA, 13);
    fl_color(Theme::rgb(fg));
    fl_draw(label, r.x, r.y, r.w, r.h, FL_ALIGN_CENTER);
}

void Overlay::draw() {
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    const unsigned dim = ColorMath::ensure_contrast(lerp(panel, sc.text, Theme::muted(0.62)), panel, 70);
    const unsigned fg = ColorMath::ensure_contrast(sc.text, panel);
    const unsigned field_bg = lerp(panel, sc.bg, 0.55);
    const unsigned line = lerp(panel, sc.text, 0.14);

    // shadow, panel, border
    for (int i = 6; i >= 1; --i) {
        fl_color(Theme::rgb(lerp(sc.bg, 0x000000, 0.10 + 0.07 * (7 - i))));
        fl_rect(dlg_.x - i, dlg_.y - i + 2, dlg_.w + 2 * i, dlg_.h + 2 * i);
    }
    fl_color(Theme::rgb(panel));
    fl_rectf(dlg_.x, dlg_.y, dlg_.w, dlg_.h);
    fl_color(Theme::rgb(lerp(panel, sc.text, 0.24)));
    fl_rect(dlg_.x, dlg_.y, dlg_.w, dlg_.h);

    // title
    fl_font(FL_HELVETICA_BOLD, 15);
    fl_color(Theme::rgb(fg));
    fl_draw(title_.c_str(), dlg_.x + PAD + 2, dlg_.y, dlg_.w - 80, TITLE_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    {
        const int cx = close_r_.x + close_r_.w / 2, cy = close_r_.y + close_r_.h / 2;
        if (hover_ == CLOSE) { fl_color(Theme::rgb(lerp(panel, sc.text, 0.14))); fl_rectf(close_r_.x, close_r_.y, close_r_.w, close_r_.h); }
        fl_color(Theme::rgb(hover_ == CLOSE ? fg : dim));
        fl_line_style(FL_SOLID, 2);
        fl_line(cx - 4, cy - 4, cx + 4, cy + 4);
        fl_line(cx - 4, cy + 4, cx + 4, cy - 4);
        fl_line_style(FL_SOLID, 0);
    }
    fl_color(Theme::rgb(line));
    fl_xyline(dlg_.x, dlg_.y + TITLE_H - 1, dlg_.x + dlg_.w - 1);

    // toolbar: up, path, hidden, kind
    {
        const bool hot = hover_ == UP;
        if (hot || pressed_ == UP) { fl_color(Theme::rgb(lerp(panel, sc.text, 0.14))); fl_rectf(tool_up_.x, tool_up_.y, tool_up_.w, tool_up_.h); }
        const int cx = tool_up_.x + tool_up_.w / 2, cy = tool_up_.y + tool_up_.h / 2;
        fl_color(Theme::rgb(hot ? fg : dim));
        fl_line_style(FL_SOLID, 2);
        fl_line(cx - 5, cy + 1, cx, cy - 4);
        fl_line(cx, cy - 4, cx + 5, cy + 1);
        fl_line(cx, cy - 4, cx, cy + 5);
        fl_line_style(FL_SOLID, 0);

        fl_color(Theme::rgb(field_bg));
        fl_rectf(path_r_.x, path_r_.y, path_r_.w, path_r_.h);
        fl_color(Theme::rgb(Fl::focus() == path_in_ ? lerp(panel, sc.blue, 0.85) : lerp(panel, sc.text, 0.18)));
        fl_rect(path_r_.x, path_r_.y, path_r_.w, path_r_.h);

        const Rect* chips[2] = {&hidden_r_, &kind_r_};
        const char* labels[2] = {"Hidden", text_only_ ? "Text files" : "All files"};
        const bool on[2] = {show_hidden_, text_only_};
        const Part ps[2] = {HIDDEN, KIND};
        for (int i = 0; i < 2; ++i) {
            const Rect& r = *chips[i];
            const bool h2 = hover_ == ps[i];
            fl_color(Theme::rgb(on[i] ? lerp(panel, sc.blue, 0.30) : (h2 ? lerp(panel, sc.text, 0.12) : lerp(panel, sc.text, 0.06))));
            fl_rectf(r.x, r.y, r.w, r.h);
            fl_color(Theme::rgb(on[i] ? lerp(panel, sc.blue, 0.75) : lerp(panel, sc.text, 0.20)));
            fl_rect(r.x, r.y, r.w, r.h);
            fl_font(FL_HELVETICA, 12);
            fl_color(Theme::rgb(on[i] || h2 ? fg : dim));
            fl_draw(labels[i], r.x, r.y, r.w, r.h, FL_ALIGN_CENTER);
        }
    }
    fl_color(Theme::rgb(line));
    fl_xyline(dlg_.x, dlg_.y + TITLE_H + TOOL_H - 1, dlg_.x + dlg_.w - 1);

    // places
    fl_color(Theme::rgb(lerp(panel, sc.bg, 0.25)));
    fl_rectf(places_r_.x, places_r_.y, places_r_.w, places_r_.h);
    fl_color(Theme::rgb(line));
    fl_yxline(places_r_.x + places_r_.w - 1, places_r_.y, places_r_.y + places_r_.h);
    for (size_t i = 0; i < places_.size(); ++i) {
        const int py = places_r_.y + 8 + static_cast<int>(i) * 30;
        const bool here = places_[i].path == cwd_;
        const bool hot = hover_ == PLACE0 + static_cast<int>(i);
        if (here || hot) {
            fl_color(Theme::rgb(lerp(panel, sc.text, here ? 0.15 : 0.075)));
            FlatLook::fill_round(places_r_.x + 6, py, places_r_.w - 13, 28, 7);
        }
        FlatLook::draw_icon(FlatLook::ICON_FOLDER, places_r_.x + 14, py + 6, lerp(panel, sc.yellow, here || hot ? 1.0 : 0.78));
        fl_font(FL_HELVETICA, 13);
        fl_color(Theme::rgb(here || hot ? fg : lerp(dim, fg, 0.55)));
        fl_draw(places_[i].label.c_str(), places_r_.x + 38, py, places_r_.w - 46, 28, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    }

    // list background and header
    fl_color(Theme::rgb(sc.bg));
    fl_rectf(list_r_.x, list_r_.y, list_r_.w + SB_W, list_r_.h);
    fl_color(Theme::rgb(lerp(panel, sc.bg, 0.5)));
    fl_rectf(header_r_.x, header_r_.y, header_r_.w, header_r_.h);
    fl_color(Theme::rgb(line));
    fl_xyline(header_r_.x, header_r_.y + header_r_.h - 1, header_r_.x + header_r_.w - 1);
    {
        const int date_x = header_r_.x + header_r_.w - SB_W - DATE_W;
        const int size_x = date_x - SIZE_W;
        struct Col { const char* label; int x, w; SortKey key; Part part; Fl_Align al; } cols[3] = {
            {"Name", header_r_.x + NAME_X, size_x - header_r_.x - NAME_X, BY_NAME, H_NAME, FL_ALIGN_LEFT},
            {"Size", size_x, SIZE_W - 10, BY_SIZE, H_SIZE, FL_ALIGN_RIGHT},
            {"Modified", date_x + 10, DATE_W - 10, BY_DATE, H_DATE, FL_ALIGN_LEFT}};
        fl_font(FL_HELVETICA, 12);
        for (int i = 0; i < 3; ++i) {
            const bool cur = sort_key_ == cols[i].key;
            fl_color(Theme::rgb(cur || hover_ == cols[i].part ? fg : dim));
            std::string t = cols[i].label;
            fl_draw(t.c_str(), cols[i].x, header_r_.y, cols[i].w, header_r_.h, cols[i].al | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
            if (cur) {   // arrow next to the label
                const int tw = static_cast<int>(fl_width(t.c_str()));
                const int ax = cols[i].al == FL_ALIGN_RIGHT ? cols[i].x + cols[i].w - tw - 12 : cols[i].x + tw + 8;
                const int ay = header_r_.y + header_r_.h / 2;
                if (sort_asc_) fl_polygon(ax - 3, ay + 2, ax + 3, ay + 2, ax, ay - 2);
                else fl_polygon(ax - 3, ay - 2, ax + 3, ay - 2, ax, ay + 2);
            }
        }
    }

    // rows
    fl_push_clip(list_r_.x, list_r_.y, list_r_.w, list_r_.h);
    const int first = scroll_ / ROW_H;
    const int date_x = list_r_.x + list_r_.w - DATE_W;
    const int size_x = date_x - SIZE_W;
    for (int v = first; v < static_cast<int>(view_.size()); ++v) {
        const int ry = list_r_.y + v * ROW_H - scroll_;
        if (ry >= list_r_.y + list_r_.h) break;
        const Entry& e = entries_[static_cast<size_t>(view_[static_cast<size_t>(v)])];
        const bool sel = selected_.count(e.name) != 0;
        const bool hot = v == hover_row_;
        const bool up = e.name == "..";
        const int px = list_r_.x + ROW_INSET, pw = list_r_.w - 2 * ROW_INSET;
        if (sel || hot) {                                   // the same rounded pills as the sidebar
            fl_color(Theme::rgb(lerp(sc.bg, sc.text, sel ? 0.15 : 0.075)));
            FlatLook::fill_round(px, ry + 2, pw, ROW_H - 4, 7);
        }
        const bool lit = sel || hot;
        unsigned icon_col;
        if (up) icon_col = lerp(sc.bg, sc.text, Theme::muted(0.5));
        else if (e.is_dir) icon_col = lerp(sc.bg, sc.yellow, lit ? 1.0 : 0.78);
        else icon_col = lerp(sc.bg, sc.text, lit ? Theme::muted(0.8) : Theme::muted(0.5));
        FlatLook::draw_icon(up ? FlatLook::ICON_UP : (e.is_dir ? FlatLook::ICON_FOLDER : FlatLook::ICON_FILE),
                            px + 9, ry + (ROW_H - 16) / 2, icon_col);
        const unsigned text_bg = lerp(sc.bg, sc.text, sel ? 0.15 : (hot ? 0.075 : 0.0));
        const unsigned name_col = lerp(text_bg, ColorMath::ensure_contrast(sc.text, text_bg), lit ? 1.0 : Theme::muted(0.84));
        const unsigned dim_col = ColorMath::ensure_contrast(lerp(sc.bg, sc.text, Theme::muted(0.55)), text_bg, 80);
        fl_font(FL_HELVETICA, 14);
        fl_color(Theme::rgb(up ? lerp(text_bg, sc.text, Theme::muted(0.55)) : (e.name[0] == '.' ? dim_col : name_col)));
        fl_draw(e.name.c_str(), list_r_.x + NAME_X, ry, size_x - list_r_.x - NAME_X - 6, ROW_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
        fl_font(FL_HELVETICA, 12);
        fl_color(Theme::rgb(dim_col));
        if (e.name != "..") {
            if (!e.is_dir && e.mtime) fl_draw(format_size(e.size).c_str(), size_x, ry, SIZE_W - 10, ROW_H, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
            fl_draw(format_time(e.mtime).c_str(), date_x + 10, ry, DATE_W - 10, ROW_H, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
        }
    }
    if (view_.empty()) {
        fl_font(FL_HELVETICA, 13);
        fl_color(Theme::rgb(lerp(sc.bg, sc.text, Theme::muted(0.5))));
        fl_draw(name_in_->size() ? "No match" : "Nothing to show here", list_r_.x, list_r_.y, list_r_.w, 60, FL_ALIGN_CENTER);
    }
    fl_pop_clip();
    if (sb_->visible()) draw_child(*sb_);

    // footer
    const int fy = dlg_.y + dlg_.h - FOOT_H;
    fl_color(Theme::rgb(line));
    fl_xyline(dlg_.x, fy, dlg_.x + dlg_.w - 1);
    {
        std::string msg = message_;
        bool bad = message_bad_;
        if (msg.empty()) {
            int dirs = 0, files = 0;
            for (size_t v = 0; v < view_.size(); ++v) {
                const Entry& e = entries_[static_cast<size_t>(view_[v])];
                if (e.name == "..") continue;
                if (e.is_dir) ++dirs; else ++files;
            }
            msg = selected_.size() > 1 ? std::to_string(selected_.size()) + " selected"
                                       : std::to_string(dirs) + (dirs == 1 ? " folder, " : " folders, ") + std::to_string(files) + (files == 1 ? " file" : " files");
            bad = false;
        }
        fl_font(FL_HELVETICA, 12);
        fl_color(Theme::rgb(bad ? ColorMath::ensure_contrast(lerp(panel, ERROR_RED, 0.9), panel, 60) : dim));
        fl_draw(msg.c_str(), dlg_.x + PAD + 2, fy + 6, dlg_.w - 2 * PAD, 20, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    }
    fl_color(Theme::rgb(field_bg));
    fl_rectf(name_r_.x, name_r_.y, name_r_.w, name_r_.h);
    fl_color(Theme::rgb(Fl::focus() == name_in_ ? lerp(panel, sc.blue, 0.85) : lerp(panel, sc.text, 0.18)));
    fl_rect(name_r_.x, name_r_.y, name_r_.w, name_r_.h);
    draw_child(*path_in_);
    draw_child(*name_in_);
    if (!name_in_->size()) {
        fl_font(FL_HELVETICA, 13);
        fl_color(Theme::rgb(dim));
        fl_draw(mode_ == OPEN_FILES ? "Type to filter, or a path" : "File name", name_in_->x() + 3, name_in_->y(), name_in_->w(), name_in_->h(), FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    }
    draw_button(cancel_r_, "Cancel", false, hover_ == CANCEL, pressed_ == CANCEL);
    draw_button(ok_r_, primary_label().c_str(), true, hover_ == OK, pressed_ == OK);
}

}  // namespace

bool active() { return g_active; }
Fl_Widget* top() { return g_overlay; }

bool run(Fl_Window* parent, Mode mode, const std::string& title, const std::string& dir,
         const std::string& name, std::vector<std::string>& out) {
    if (!parent) parent = Fl::first_window();
    if (!parent || g_active) return false;
    g_active = true;
    Fl_Widget* previous_focus = Fl::focus();      // gets the keyboard back afterwards
    Fl_Group::current(nullptr);
    Overlay* ov = new Overlay(mode, title, dir, name);
    parent->add(ov);
    g_overlay = ov;
    ov->resize(0, 0, parent->w(), parent->h());
    ov->start();
    parent->redraw();
    while (!ov->finished() && parent->shown()) {
        Fl::wait();
        if (ov->w() != parent->w() || ov->h() != parent->h()) ov->resize(0, 0, parent->w(), parent->h());
    }
    const bool ok = ov->accepted();
    out = ov->result();
    parent->cursor(FL_CURSOR_DEFAULT);
    parent->remove(ov);
    g_overlay = nullptr;
    delete ov;
    parent->redraw();
    g_active = false;
    if (previous_focus && previous_focus->window() == parent) previous_focus->take_focus();
    return ok && !out.empty();
}

}  // namespace FileChooser
