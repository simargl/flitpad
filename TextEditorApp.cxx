#include "TextEditorApp.h"
#include "FindBar.h"
#include "OutputPane.h"
#include "Dialogs.h"
#include "TabData.h"
#include "Highlighter.h"
#include "EditHelpers.h"
#include "PathUtil.h"
#include "ChooserLogic.h"
#include "Theme.h"
#include "CodeEditor.h"
#include "TabSwitcher.h"
#include "IconFont.h"
#include "TextFile.h"
#include "Encoding.h"
#include "NativeTheme.h"
#include "StatusBar.h"
#include "Splitter.h"
#include "Palette.h"
#include "FlatLook.h"
#include "ProjectIndex.h"
#include "Fuzzy.h"
#include <FL/fl_draw.H>
#include <chrono>
#include <ctime>
#include <map>
#include <FL/filename.H>
#include <FL/Fl_RGB_Image.H>
#include "FileChooser.h"
#include "FontPick.h"
#include "Recovery.h"
#include "RecentFiles.h"
#include "SymbolPanel.h"
#include "Completion.h"
#include "CompletionPopup.h"
#include <cstdint>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <vector>

static_assert(TextEditorApp::STYLE_COUNT == Highlighter::TOTAL_STYLE_COUNT, "style table size mismatch");

static const int DEFAULT_FONT_SIZE = 17;
static const char* const DEFAULT_FONT_NAME = "auto";   // Flitpad picks a good monospace font (see FontPick.h)
static const int MIN_FONT_SIZE = 9;
static const int MAX_FONT_SIZE = 40;
static const int TAB_WIDTH = 4;

// Window layout: the widgets fill the window edge to edge, with no margins, so a
// maximized window puts the editor's scrollbar exactly on the screen edge.
static const int SIDEBAR_WIDTH = 230;
static const int STATUS_HEIGHT = 26;
static const int SIDEBAR_HEADER = 42;

// context-menu / shortcut commands
enum MenuCommand {
    CMD_UNDO = 1, CMD_REDO, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_SELECT_ALL, CMD_COMMENT,
    CMD_DUPLICATE_LINE, CMD_DELETE_LINE, CMD_LINE_UP, CMD_LINE_DOWN, CMD_THEME
};

enum SidebarCommand { SB_NEW_FILE = 1, SB_RENAME, SB_DELETE, SB_COPY_PATH, SB_REFRESH };
enum TabCommand { TAB_CLOSE = 1, TAB_CLOSE_OTHERS, TAB_CLOSE_ALL, TAB_COPY_PATH };

namespace {

// "Long name.txt" cut to fit `max_w` pixels with the current font, ending in "..." (UTF-8 safe).
std::string fit_text(const std::string& s, int max_w) {
    if (max_w <= 0) return std::string();
    if (static_cast<int>(fl_width(s.c_str())) <= max_w) return s;
    std::string t = s;
    while (!t.empty()) {
        do { t.erase(t.size() - 1); } while (!t.empty() && (static_cast<unsigned char>(t[t.size() - 1]) & 0xC0) == 0x80);
        if (static_cast<int>(fl_width((t + "...").c_str())) <= max_w) return t + "...";
    }
    return "...";
}

}  // namespace

// The folder name above the file list: left aligned with the icons of the rows, cut with "..." when long.
class SidebarHeader : public Fl_Box {
public:
    SidebarHeader(int x, int y, int w, int h) : Fl_Box(x, y, w, h) {}

protected:
    void draw() override {
        fl_color(color());
        fl_rectf(x(), y(), w(), h());
        if (!label() || !*label()) return;
        fl_font(labelfont(), labelsize());
        fl_color(labelcolor());
        const int tx = x() + 6 + 9;                                   // the icon column of the rows
        const std::string shown = fit_text(label(), x() + w() - 10 - tx);
        fl_draw(shown.c_str(), tx, y() + (h() + fl_height()) / 2 - fl_descent() + 2);
    }
};

CustomFileBrowser::CustomFileBrowser(int x, int y, int w, int h, TextEditorApp* app, const char* l)
    : Fl_Browser(x, y, w, h, l), app_(app) {}

CustomFileBrowser::~CustomFileBrowser() {}

void CustomFileBrowser::item_draw(void* item, int X, int Y, int W, int H) const {
    (void)W;
    const ColorSchemes::Scheme& sc = Theme::scheme();
    const unsigned panel = Theme::panel_hex();
    const std::string raw = item_text(item) ? item_text(item) : "";
    const bool up = (raw == "../" || raw == "..");
    const bool is_dir = !up && !raw.empty() && raw[raw.size() - 1] == '/';
    const std::string name = up ? ".." : (is_dir ? raw.substr(0, raw.size() - 1) : raw);
    const bool selected = item_selected(item) != 0;
    const bool hovered = (item == hover_item_);

    // the pill: a little inset from the sidebar edges (and from the scrollbar)
    const int right_edge = x() + w() - (scrollbar.visible() ? scrollbar.w() : 0) - 6;
    const int px = x() + 6, py = Y + 2, pw = right_edge - px, ph = H - 4;
    if (pw < 20) return;
    (void)X;
    if (selected || hovered) {
        fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, selected ? 0.15 : 0.075)));
        FlatLook::fill_round(px, py, pw, ph, 7);
    }

    const double text_mix = (selected || hovered) ? 1.0 : Theme::muted(0.84);
    const unsigned text_hex = ColorMath::blend(panel, ColorMath::ensure_contrast(sc.text, panel), text_mix);
    unsigned icon_hex;
    if (up) icon_hex = ColorMath::blend(panel, sc.text, Theme::muted(0.5));
    else if (is_dir) icon_hex = ColorMath::blend(panel, sc.yellow, (selected || hovered) ? 1.0 : 0.78);
    else icon_hex = ColorMath::blend(panel, sc.text, (selected || hovered) ? Theme::muted(0.8) : Theme::muted(0.5));

    const int icon_x = px + 9, icon_y = py + (ph - 16) / 2;
    FlatLook::draw_icon(up ? FlatLook::ICON_UP : (is_dir ? FlatLook::ICON_FOLDER : FlatLook::ICON_FILE), icon_x, icon_y, icon_hex);

    const int tx = icon_x + 16 + 9;
    fl_font(textfont(), textsize());
    fl_color(Theme::rgb(up ? ColorMath::blend(panel, sc.text, Theme::muted(0.55)) : text_hex));
    fl_push_clip(px, py, pw, ph);
    const std::string shown = fit_text(name, px + pw - 8 - tx);
    fl_draw(shown.c_str(), tx, py + (ph + fl_height()) / 2 - fl_descent());
    fl_pop_clip();
}

// Fl_Browser owns its scrollbars as plain members, so they cannot be swapped for SlimScrollbar
// the way the editor's can. They are painted over instead (they still do the scrolling).
void CustomFileBrowser::draw() {
    // FLTK outlines the selected row with a dotted rectangle while the browser has the keyboard focus
    // (after a right-click or arrow keys); the rows draw their own selection, so switch that off here.
    const int visible_focus = Fl::visible_focus();
    Fl::visible_focus(0);
    Fl_Browser::draw();
    Fl::visible_focus(visible_focus);
    if (scrollbar.visible()) FlatLook::draw_slim(scrollbar, sb_hover_ == 1, Fl::pushed() == &scrollbar, Theme::panel_hex());
    if (hscrollbar.visible()) FlatLook::draw_slim(hscrollbar, sb_hover_ == 2, Fl::pushed() == &hscrollbar, Theme::panel_hex());
}

int CustomFileBrowser::handle(int event) {
    if (event == FL_ENTER || event == FL_MOVE || event == FL_LEAVE) {
        int now = 0;
        if (event != FL_LEAVE) {
            if (scrollbar.visible() && Fl::event_inside(&scrollbar)) now = 1;
            else if (hscrollbar.visible() && Fl::event_inside(&hscrollbar)) now = 2;
        }
        if (now != sb_hover_) { sb_hover_ = now; redraw(); }
        void* over = (event == FL_LEAVE || now != 0) ? nullptr : find_item(Fl::event_y());
        if (over != hover_item_) { hover_item_ = over; redraw(); }
    }
    if (event == FL_DND_ENTER || event == FL_DND_DRAG || event == FL_DND_RELEASE || event == FL_DND_LEAVE) return 1;
    if (event == FL_PASTE && Fl::event_text() &&
        app_->open_dropped(std::string(Fl::event_text(), static_cast<size_t>(Fl::event_length()))))
        return 1;
    if (event == FL_PUSH && Fl::event_button() == FL_RIGHT_MOUSE) {
        // Let the browser select the item under the mouse, but without running our
        // callback (which would open the file); then show the context menu.
        const uchar saved = when();
        when(FL_WHEN_NEVER);
        Fl_Browser::handle(event);
        when(saved);
        take_focus();
        app_->show_sidebar_menu();
        return 1;
    }
    if (event == FL_KEYBOARD) {
        int key = Fl::event_key();
        if (value() > 0) {
            if (key == (FL_F + 2)) {
                app_->rename_selected_file();
                return 1;
            }
            if (key == FL_Delete) {
                app_->delete_selected_file();
                return 1;
            }
        }
    }
    return Fl_Browser::handle(event);
}

// Letters match Highlighter::Style; entries 23..45 are the "icon twins" of 0..22.
// The contents come from the active colour scheme (rebuild_style_table()).
Fl_Text_Editor::Style_Table_Entry TextEditorApp::style_table_[TextEditorApp::STYLE_COUNT];

static std::string home_file(const char* name) {
    const char* home = getenv("HOME");
    if (!home) home = getenv("USERPROFILE");
    if (home) return std::string(home) + "/" + name;
    return name;
}

static bool ends_with_slash(const std::string& s) {
    return !s.empty() && (s[s.size() - 1] == '/' || s[s.size() - 1] == '\\');
}

static std::string join_path(const std::string& dir, const std::string& name) {
    std::string p = dir;
    if (!p.empty() && !ends_with_slash(p)) p += "/";
    return p + name;
}

static std::string buffer_range(Fl_Text_Buffer* buf, int a, int b) {
    char* raw = buf->text_range(a, b);
    std::string s = raw ? raw : "";
    std::free(raw);
    return s;
}

std::string TextEditorApp::get_absolute_path(const std::string& path) {
    std::string cleaned = path;
    if (cleaned.rfind("file://", 0) == 0) {
        cleaned = PathUtil::url_decode(cleaned.substr(7));
        if (cleaned.rfind("localhost", 0) == 0) cleaned = cleaned.substr(9);
    }

    char abs_path[1024];
    if (fl_filename_absolute(abs_path, sizeof(abs_path), cleaned.c_str())) {
        cleaned = std::string(abs_path);
    }
    std::replace(cleaned.begin(), cleaned.end(), '\\', '/');
    return cleaned;
}

// Identity of a file: absolute, symlinks resolved. Two tabs are the same document
// exactly when their canonical paths are equal. get_absolute_path() is only a
// lexical clean-up and would treat link/a.txt and real/a.txt as different files.
std::string TextEditorApp::canonical_path(const std::string& path) {
    return PathUtil::canonical(get_absolute_path(path));
}

std::string TextEditorApp::get_session_file_path() { return home_file(".flitpad_session"); }
std::string TextEditorApp::get_command_file_path() { return home_file(".flitpad_commands"); }
std::string TextEditorApp::get_lock_file_path() { return home_file(".flitpad_lock"); }

void TextEditorApp::poll_commands_cb(void* data) {
    TextEditorApp* self = static_cast<TextEditorApp*>(data);
    std::string cmd_path = self->get_command_file_path();
    std::ifstream file(cmd_path.c_str());
    if (file.is_open()) {
        std::string line;
        std::vector<std::string> files_to_open;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) files_to_open.push_back(line);
        }
        file.close();
        std::remove(cmd_path.c_str());

        for (size_t i = 0; i < files_to_open.size(); ++i) self->open_file(files_to_open[i]);
        if (!files_to_open.empty()) {
            self->show();  // raise the window when another instance handed us files
            self->redraw();
        }
    }
    Fl::repeat_timeout(0.5, poll_commands_cb, data);
}

// ---------------------------------------------------------------------------
// syntax highlighting plumbing
// ---------------------------------------------------------------------------

// Re-highlights the whole buffer, but only touches the part of the style buffer
// that actually changed, so FLTK redraws as little as possible.
void TextEditorApp::restyle_tab(TabData* tab) {
    if (!tab || !tab->buffer || !tab->style_buffer) return;
    tab->restyle_pending = false;

    Fl_Text_Buffer* sbuf = tab->style_buffer;
    const int length = tab->buffer->length();
    if (length == 0) {
        sbuf->text("");
        return;
    }

    std::string text = buffer_range(tab->buffer, 0, length);
    std::string styles = Highlighter::highlight(tab->language, text);
    styles.resize(static_cast<size_t>(length), 'A');

    // first document with private-use glyphs: look for an icon font (once)
    TextEditorApp* app = tab->tabs ? static_cast<TextEditorApp*>(tab->tabs->top_window()) : nullptr;
    if (app && !app->icon_font_resolved_ &&
        std::any_of(styles.begin(), styles.end(), [](char c) { return c >= 'A' + Highlighter::ICON_STYLE_OFFSET; }))
        app->resolve_icon_font();

    std::string old_styles = buffer_range(sbuf, 0, sbuf->length());
    if (old_styles.size() != styles.size()) {
        sbuf->text(styles.c_str());
        return;
    }
    size_t first = 0;
    while (first < styles.size() && styles[first] == old_styles[first]) ++first;
    if (first == styles.size()) return;  // nothing changed
    size_t last = styles.size();
    while (last > first && styles[last - 1] == old_styles[last - 1]) --last;
    sbuf->replace(static_cast<int>(first), static_cast<int>(last), styles.substr(first, last - first).c_str());
}

void TextEditorApp::restyle_timeout_cb(void* data) {
    restyle_tab(static_cast<TabData*>(data));
}

// Called synchronously on every buffer change. It only keeps the style buffer the
// same length as the text (new text inherits the style before it, so typing inside
// a comment does not flicker) and schedules the real work a few ms later.
void TextEditorApp::style_update_cb(int pos, int n_inserted, int n_deleted, int, const char*, void* cb_arg) {
    if (n_inserted == 0 && n_deleted == 0) return;  // selection change only
    TabData* tab = static_cast<TabData*>(cb_arg);
    if (!tab || !tab->buffer || !tab->style_buffer) return;

    Fl_Text_Buffer* sbuf = tab->style_buffer;
    if (n_inserted > 0) {
        char inherit = 'A';
        if (pos > 0 && pos <= sbuf->length()) inherit = sbuf->byte_at(pos - 1);
        sbuf->replace(pos, pos + n_deleted, std::string(static_cast<size_t>(n_inserted), inherit).c_str());
    } else {
        sbuf->remove(pos, pos + n_deleted);
    }

    if (!tab->restyle_pending) {
        tab->restyle_pending = true;
        double delay = 0.02 + tab->buffer->length() / 4000000.0;  // bigger files re-highlight less eagerly
        Fl::add_timeout(delay, restyle_timeout_cb, tab);
    }
}

static double steady_seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void TextEditorApp::buffer_modified_cb(int pos, int n_inserted, int n_deleted, int, const char* deleted_text, void* cb_arg) {
    if (n_inserted == 0 && n_deleted == 0) return;
    TabData* tab = static_cast<TabData*>(cb_arg);
    if (!tab->undoing) {
        tab->undo.record(pos, n_deleted > 0 && deleted_text ? std::string(deleted_text, static_cast<size_t>(n_deleted)) : std::string(),
                         n_inserted > 0 ? buffer_range(tab->buffer, pos, pos + n_inserted) : std::string(), steady_seconds());
    }
    TextEditorApp* app = tab->tabs ? static_cast<TextEditorApp*>(tab->tabs->top_window()) : nullptr;
    tab->recovery_dirty = true;
    if (!tab->is_modified) {
        tab->is_modified = true;
        if (app) app->update_tab_label(tab);
    }
    if (app && app->find_bar_ && app->get_current_tab() == tab) app->find_bar_->buffer_changed();
    if (app && app->symbols_ && app->get_current_tab() == tab) app->schedule_symbols();
    const bool undo_or_shortcut = Fl::event() == FL_KEYBOARD && (Fl::event_state() & (FL_CTRL | FL_META | FL_ALT));   // Ctrl+Z puts a letter back: not typing
    if (app && app->autocomplete_on_ && !undo_or_shortcut && n_inserted == 1 && n_deleted == 0 && app->get_current_tab() == tab &&
        Completion::is_word_byte(static_cast<unsigned char>(tab->buffer->byte_at(pos))))
        app->ac_schedule();   // one typed word character: offer completions once typing pauses
}

void TextEditorApp::symbols_timeout_cb(void* data) { static_cast<TextEditorApp*>(data)->refresh_symbols(); }

void TextEditorApp::schedule_symbols() {
    Fl::remove_timeout(symbols_timeout_cb, this);
    Fl::add_timeout(0.5, symbols_timeout_cb, this);   // after typing pauses
}

void TextEditorApp::refresh_symbols() {
    if (!symbols_) return;
    Fl::remove_timeout(symbols_timeout_cb, this);
    TabData* tab = get_current_tab();
    symbols_tab_ = tab;
    const size_t before = symbols_->count();
    if (!tab || !symbols_on_ || tab->buffer->length() > 2 * 1024 * 1024) {
        symbols_->set_symbols(std::vector<Fuzzy::Symbol>());
    } else {
        char* text = tab->buffer->text();
        const std::string content = text ? text : "";
        std::free(text);
        symbols_->set_symbols(Fuzzy::find_symbols(tab->language, content));
    }
    if ((before == 0) != (symbols_->count() == 0)) layout();   // the section appears or goes away
    sync_symbol_cursor();
}

void TextEditorApp::sync_symbol_cursor() {
    TabData* tab = get_current_tab();
    if (!symbols_ || !tab || tab != symbols_tab_ || symbols_->count() == 0) return;
    symbols_->set_current_line(tab->buffer->count_lines(0, tab->editor->insert_position()));
}

void TextEditorApp::undo_redo(bool redo) {
    TabData* tab = get_current_tab();
    if (!tab) return;
    ac_close();
    UndoStack::Edit e;
    if (!(redo ? tab->undo.redo(e) : tab->undo.undo(e))) { set_status_message(redo ? "Nothing to redo" : "Nothing to undo"); return; }
    Fl_Text_Buffer* buf = tab->buffer;
    const int from = e.pos;
    const int to = from + static_cast<int>(redo ? e.removed.size() : e.added.size());
    if (from < 0 || to > buf->length()) {   // the text changed behind the steps' back
        tab->undo.clear();
        set_status_message("Undo history no longer fits the text and was cleared");
        return;
    }
    const std::string& with = redo ? e.added : e.removed;
    tab->undoing = true;
    buf->unselect();
    buf->replace(from, to, with.c_str());
    tab->undoing = false;
    tab->editor->insert_position(from + static_cast<int>(with.size()));
    tab->editor->show_insert_position();
    update_status_bar();
}

void TextEditorApp::toggle_symbols() {
    symbols_on_ = !symbols_on_;
    refresh_symbols();
    layout();
}

void TextEditorApp::tab_action(int action) {
    switch (action) {
        case CustomTabs::ACT_OPEN: open_file_dialog(); break;
        case CustomTabs::ACT_SAVE: save_current_file(); break;
        case CustomTabs::ACT_RUN: if (runner_.running()) stop_run(); else run_current(); break;
        default: show_palette(""); break;
    }
    if (tabs_) tabs_->redraw_bar();
}

void TextEditorApp::update_tab_label(TabData* tab) {
    tab->group->copy_label(tab->filename.c_str());   // the tab bar draws the unsaved-changes dot itself
    if (tabs_) tabs_->redraw_bar();
    update_window_title();   // the title shows the "*"; saving by keyboard never reaches update_status_bar()
}

// "name * - FlitPad" for the current tab. Only touches the window when the text changes.
void TextEditorApp::update_window_title() {
    TabData* tab = get_current_tab();
    if (tabs_) tabs_->redraw_bar();   // the Save and Run buttons follow the current tab
    const std::string title = tab ? tab->filename + (tab->is_modified ? " *" : "") + " - FlitPad" : std::string("FlitPad");
    if (title != window_title_) {
        window_title_ = title;
        copy_label(title.c_str());
    }
}

void TextEditorApp::set_status_message(const std::string& message) {
    status_bar_->set_left(message);
}

void TextEditorApp::update_status_bar() {
    TabData* tab = get_current_tab();
    if (run_visible_ && tab != run_field_tab_) load_run_field();
    if (symbols_) { if (tab != symbols_tab_) refresh_symbols(); else sync_symbol_cursor(); }
    if (find_bar_) find_bar_->sync_editor();   // a tab switch moves the match highlights
    update_window_title();   // also follows tab switches
    std::vector<StatusBar::Segment> segs;
    if (!tab) {
        status_bar_->set_left("No file open");
        StatusBar::Segment enc = {StatusBar::SEG_ENC, "UTF-8", false};
        segs.push_back(enc);
        status_bar_->set_segments(segs);
        return;
    }
    Fl_Text_Buffer* buf = tab->buffer;
    const int pos = tab->editor->insert_position();
    const int line = buf->count_lines(0, pos) + 1;
    const int col = buf->count_displayed_characters(buf->line_start(pos), pos) + 1;

    StatusBar::Segment p = {StatusBar::SEG_POS, "Ln " + std::to_string(line) + ", Col " + std::to_string(col), true};
    segs.push_back(p);
    int s = 0, e = 0;
    if (buf->selection_position(&s, &e) && e > s) {
        StatusBar::Segment sel = {StatusBar::SEG_SEL, std::to_string(e - s) + " selected", false};
        segs.push_back(sel);
    }
    StatusBar::Segment enc = {StatusBar::SEG_ENC, tab->encoding, true};
    StatusBar::Segment eol = {StatusBar::SEG_EOL, tab->crlf ? "CRLF" : "LF", true};
    StatusBar::Segment lang = {StatusBar::SEG_LANG, tab->language, true};
    segs.push_back(enc);
    segs.push_back(eol);
    segs.push_back(lang);
    status_bar_->set_segments(segs);
    status_bar_->set_left(tab->is_untitled ? std::string("(unsaved)") : tab->filepath);
    static_cast<CodeEditor*>(tab->editor)->refresh_overlays();
}

void TextEditorApp::tabs_cb(Fl_Widget* w, void* data) {
    TextEditorApp* self = static_cast<TextEditorApp*>(data);
    Fl_Tabs* tabs = static_cast<Fl_Tabs*>(w);
    Fl_Widget* current_tab = tabs->value();
    if (!current_tab) return;

    for (size_t i = 0; i < self->open_tabs_.size(); ++i) {
        TabData* tab = self->open_tabs_[i];
        if (tab->group == current_tab) {
            tab->editor->take_focus();
            size_t last_slash = tab->filepath.find_last_of("/\\");
            if (last_slash != std::string::npos && !tab->is_untitled) {
                std::string dir = tab->filepath.substr(0, last_slash);
                if (!dir.empty() && self->canonical_path(dir) != self->canonical_path(self->current_dir_)) self->set_current_dir(dir);
            }
            break;
        }
    }
    self->update_status_bar();
    self->check_external_change(self->get_current_tab());
}

// ---------------------------------------------------------------------------
// sidebar
// ---------------------------------------------------------------------------

static bool is_parent_entry(const std::string& name) { return name == ".." || name == "../"; }

void TextEditorApp::load_directory(const std::string& dir) {
    file_browser_->clear();

    std::vector<std::string> folder_list;
    std::vector<std::string> file_list;

    dirent** files = nullptr;
    const int n = fl_filename_list(dir.c_str(), &files, fl_casenumericsort);
    if (n > 0) {
        for (int i = 0; i < n; ++i) {
            if (!files[i]) continue;
            const std::string filename = files[i]->d_name;
            std::free(files[i]);

            // "." and ".." are skipped here: the way up is always added below, because the
            // platform listing does not reliably include it (an empty folder on Windows had no "../")
            if (filename == "." || filename == "./" || is_parent_entry(filename)) continue;

            if (fl_filename_isdir(join_path(dir, filename).c_str())) folder_list.push_back(filename);
            else file_list.push_back(filename);
        }
        std::free(files);
    }

    // always offer "../" (also for an empty or unreadable folder), so you can never get stuck inside one
    file_browser_->add("../");
    for (size_t i = 0; i < folder_list.size(); ++i) {
        file_browser_->add(folder_list[i].c_str());
        }
    for (size_t i = 0; i < file_list.size(); ++i) {
        file_browser_->add(file_list[i].c_str());
    }
}

void TextEditorApp::set_current_dir(const std::string& dir) {
    current_dir_ = dir;
    if (file_browser_) load_directory(current_dir_);
    update_sidebar_header();
}

void TextEditorApp::new_file_in_sidebar() {
    std::string name;
    if (!Dialogs::input(this, "New File", "File name", "untitled", name, "Create") || name.empty()) return;

    std::string path = get_absolute_path(join_path(current_dir_, name));
    std::ofstream outfile(path.c_str());
    outfile.close();

    load_directory(current_dir_);
    open_file(path);
}

void TextEditorApp::rename_selected_file() {
    int line = file_browser_->value();
    if (line <= 0) return;
    const char* text = file_browser_->text(line);
    if (!text) return;

    std::string selected = text;
    if (is_parent_entry(selected)) return;

    std::string new_name;
    if (!Dialogs::input(this, "Rename", "New name for " + selected, selected, new_name, "Rename") || new_name.empty()) return;

    std::string old_path = get_absolute_path(join_path(current_dir_, selected));
    std::string new_path = get_absolute_path(join_path(current_dir_, new_name));
    const bool is_link = PathUtil::is_symlink(old_path);          // renaming a link leaves its target in place
    const std::string old_id = canonical_path(old_path);          // must be taken before the rename

    if (std::rename(old_path.c_str(), new_path.c_str()) != 0) {
        Dialogs::alert(this, "Could not rename the file.", "Rename");
        return;
    }

    size_t last_slash = new_path.find_last_of("/\\");
    std::string new_fname = (last_slash == std::string::npos) ? new_path : new_path.substr(last_slash + 1);

    for (size_t i = 0; i < open_tabs_.size() && !is_link; ++i) {
        TabData* tab = open_tabs_[i];
        if (tab->filepath == old_id) {
            tab->filepath = canonical_path(new_path);
            tab->filename = new_fname;
            apply_language(tab);
            update_tab_label(tab);
        }
    }

    load_directory(current_dir_);
    update_status_bar();
    redraw();
}

void TextEditorApp::delete_selected_file() {
    int line = file_browser_->value();
    if (line <= 0) return;
    const char* text = file_browser_->text(line);
    if (!text) return;

    std::string selected = text;
    if (is_parent_entry(selected)) return;
    std::string target_path = get_absolute_path(join_path(current_dir_, selected));
    const bool is_link = PathUtil::is_symlink(target_path);
    const std::string target_id = canonical_path(target_path);

    if (Dialogs::choice(this, "Delete file", "Delete " + selected + "? This cannot be undone.", {"Cancel", "Delete"}, 0, 0, 1) == 1) {
        if (std::remove(target_path.c_str()) != 0) {
            Dialogs::alert(this, "Could not delete " + selected + ".", "Delete file");
            return;
        }
        for (size_t i = 0; i < open_tabs_.size() && !is_link; ++i) {
            if (open_tabs_[i]->filepath == target_id) {
                destroy_tab(open_tabs_[i]);
                break;
            }
        }
        load_directory(current_dir_);
        update_status_bar();
        redraw();
    }
}

void TextEditorApp::browser_cb(Fl_Widget* w, void* data) {
    TextEditorApp* self = static_cast<TextEditorApp*>(data);
    CustomFileBrowser* fb = static_cast<CustomFileBrowser*>(w);

    int line = fb->value();
    if (line <= 0) return;
    const char* text = fb->text(line);
    if (!text) return;

    std::string target_path = self->get_absolute_path(join_path(self->current_dir_, text));

    if (fl_filename_isdir(target_path.c_str())) {
        // normalised so that "sub/" + "../" gives the parent again, not ".../sub/.." (that showed ".." in the header)
        self->set_current_dir(ChooserLogic::normalize(target_path));   // also refreshes the sidebar header
        fb->take_focus();
    } else {
        const std::string id = self->canonical_path(target_path);
        for (size_t i = 0; i < self->open_tabs_.size(); ++i) {
            if (self->open_tabs_[i]->filepath == id) {
                self->tabs_->value(self->open_tabs_[i]->group);
                self->update_status_bar();
                fb->take_focus();
                return;
            }
        }
        self->open_file(target_path, true);
    }
}

void TextEditorApp::window_close_cb(Fl_Widget*, void* data) {
    static_cast<TextEditorApp*>(data)->try_quit();
}

// ---------------------------------------------------------------------------
// construction
// ---------------------------------------------------------------------------

TextEditorApp::TextEditorApp(int width, int height, const char* title)
    : Fl_Double_Window(width, height, title), font_size_(DEFAULT_FONT_SIZE),
      icon_font_resolved_(false),
      font_regular_(FL_COURIER), font_bold_(FL_COURIER_BOLD), font_italic_(FL_COURIER_ITALIC),
      font_bold_italic_(FL_COURIER_BOLD_ITALIC), icon_font_(-1), dark_theme_(true), switcher_(nullptr),
      fonts_listed_(false), checking_changes_(false) {

    // Everything Flitpad remembers is in one file: [settings] and [recent].
    session_.load(get_session_file_path());
    session_.import_legacy_settings(home_file(".flitpad_config"));
    const Settings& st = session_.settings;
    font_size_ = st.get_int("font_size", DEFAULT_FONT_SIZE, MIN_FONT_SIZE, MAX_FONT_SIZE);
    font_name_ = st.get("font_name", DEFAULT_FONT_NAME);
    if (FontPick::is_auto(font_name_)) font_name_ = DEFAULT_FONT_NAME;     // "" and the old default "Courier"
    ui_font_name_ = st.get("ui_font");
    icon_font_name_ = st.get("icon_font");
    dark_theme_ = st.get("theme", "dark") != "light";
    Theme::set_scheme(active_scheme());
    Theme::apply();
    const bool ui_font_found = apply_ui_font();     // before any widget measures text
    const bool font_found = resolve_font(font_name_);
    italics_ = st.get_int("italics", 0, 0, 1) != 0;
    rebuild_style_table();

    Fl_Color bg_color = Theme::window_bg();
    Fl_Color panel_color = Theme::panel_bg();
    Fl_Color text_color = Theme::text();

    color(bg_color);
    callback(window_close_cb, this);

    char cwd[1024];
    if (fl_getcwd(cwd, sizeof(cwd))) current_dir_ = cwd;
    else current_dir_ = ".";
    std::replace(current_dir_.begin(), current_dir_.end(), '\\', '/');

    sidebar_w_ = st.get_int("sidebar_width", SIDEBAR_WIDTH, 140, 600);
    sidebar_visible_ = st.get_int("sidebar", 1, 0, 1) != 0;
    show_guides_ = st.get_int("indent_guides", 1, 0, 1) != 0;
    show_line_marker_ = st.get_int("line_marker", 1, 0, 1) != 0;
    match_brackets_ = st.get_int("bracket_match", 1, 0, 1) != 0;
    recovery_enabled_ = st.get_int("recovery", 1, 0, 1) != 0;
    recovery_interval_ = st.get_int("recovery_interval", 5, 1, 300);
    recovery_dir_ = home_file(".flitpad_recovery");
    run_h_ = st.get_int("run_height", 220, 80, 1200);
    symbols_on_ = st.get_int("symbols", 1, 0, 1) != 0;
    symbols_collapsed_ = st.get_int("symbols_collapsed", 0, 0, 1) != 0;
    sym_h_ = st.get_int("symbols_height", 240, 90, 1200);
    autocomplete_on_ = st.get_int("autocomplete", 1, 0, 1) != 0;
    autopair_on_ = st.get_int("autopair", 1, 0, 1) != 0;
    const int sw = sidebar_visible_ ? sidebar_w_ : 0;

    // sidebar | tabs + editor, and the status bar underneath: no gaps between them
    sidebar_header_ = new SidebarHeader(0, 0, sw, SIDEBAR_HEADER);
    sidebar_header_->box(FL_FLAT_BOX);
    sidebar_header_->color(panel_color);
    sidebar_header_->labelfont(FL_HELVETICA_BOLD);
    sidebar_header_->labelsize(14);
    sidebar_header_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

    file_browser_ = new CustomFileBrowser(0, SIDEBAR_HEADER, sw, height - STATUS_HEIGHT - SIDEBAR_HEADER, this, nullptr);
    file_browser_->box(FL_FLAT_BOX);
    file_browser_->color(panel_color);
    file_browser_->selection_color(panel_color);     // the rows draw their own selection pill
    file_browser_->textcolor(text_color);
    file_browser_->textsize(14);
    file_browser_->scrollbar_size(10);
    file_browser_->type(FL_HOLD_BROWSER);
    load_directory(current_dir_);
    file_browser_->callback(browser_cb, this);
    update_sidebar_header();

    symbols_ = new SymbolPanel(0, height - STATUS_HEIGHT - 30, sw, 30);
    symbols_->set_collapsed(symbols_collapsed_);
    symbols_->on_pick = [this](int line) { goto_line_col(line, 1); };
    symbols_->on_toggle = [this]() { symbols_collapsed_ = symbols_->collapsed(); layout(); };
    symbols_->hide();
    sym_splitter_ = new Splitter(0, 0, sw, 5);
    sym_splitter_->horizontal = true;
    sym_splitter_->on_drag = [this](int ey) { sym_h_ = std::max(90, h() - STATUS_HEIGHT - ey); layout(); };
    sym_splitter_->hide();

    CustomTabs* ctabs = new CustomTabs(sw, 0, width - sw, height - STATUS_HEIGHT);
    ctabs->on_middle_click = [this](Fl_Widget* group) { schedule_close(group); };
    ctabs->on_right_click = [this](Fl_Widget* group) { show_tab_menu(group); };
    ctabs->on_close = [this](Fl_Widget* group) { schedule_close(group); };
    ctabs->is_modified = [this](Fl_Widget* group) { TabData* t = tab_for_group(group); return t && t->is_modified; };
    ctabs->on_reordered = [this]() {
        std::vector<TabData*> ordered;
        for (int i = 0; i < tabs_->children(); ++i)
            if (TabData* t = tab_for_group(tabs_->child(i))) ordered.push_back(t);
        if (ordered.size() == open_tabs_.size()) open_tabs_.swap(ordered);
    };
    ctabs->on_action = [this](int a) {
        pending_action_ = a;   // not from inside the tab bar's own event (the action may open a dialog)
        Fl::add_timeout(0.0, [](void* d) { TextEditorApp* app = static_cast<TextEditorApp*>(d); app->tab_action(app->pending_action_); }, this);
    };
    ctabs->action_state = [this](int a) -> int {
        TabData* t = get_current_tab();
        if (a == CustomTabs::ACT_SAVE) return t && t->is_modified ? CustomTabs::ACT_NORMAL : CustomTabs::ACT_DISABLED;
        if (a == CustomTabs::ACT_RUN) return runner_.running() ? CustomTabs::ACT_ACTIVE : (t ? CustomTabs::ACT_NORMAL : CustomTabs::ACT_DISABLED);
        return CustomTabs::ACT_NORMAL;
    };
    ctabs->action_tip = [this](int a) -> std::string {
        switch (a) {
            case CustomTabs::ACT_OPEN: return "Open file...   Ctrl+O";
            case CustomTabs::ACT_SAVE: return "Save   Ctrl+S";
            case CustomTabs::ACT_RUN: return runner_.running() ? "Stop   Shift+F5" : "Run   F5";
            default: return "Search everything   Ctrl+P";
        }
    };
    ctabs->on_new_tab = [this]() {
        Fl::add_timeout(0.0, [](void* d) { static_cast<TextEditorApp*>(d)->new_file(); }, this);   // not from inside the tab bar's own event
    };
    tabs_ = ctabs;
    tabs_->box(FL_FLAT_BOX);
    tabs_->color(bg_color);
    tabs_->callback(tabs_cb, this);
    tabs_->end();

    splitter_ = new Splitter(sw - 2, 0, 5, height - STATUS_HEIGHT);
    splitter_->on_drag = [this](int ex) { set_sidebar_width(ex); };
    if (!sidebar_visible_) splitter_->hide();

    run_splitter_ = new Splitter(sw, height - STATUS_HEIGHT - run_h_ - 2, width - sw, 5);
    run_splitter_->horizontal = true;
    run_splitter_->on_drag = [this](int ey) { run_h_ = std::max(80, h() - STATUS_HEIGHT - ey); layout(); };
    run_splitter_->hide();
    run_pane_ = new OutputPane();
    run_pane_->hooks.run = [this](const std::string& cmd) { run_command(cmd); };
    run_pane_->hooks.stop = [this]() { stop_run(); };
    run_pane_->hooks.close = [this]() { show_run_pane(false); };
    run_pane_->hooks.editor_focus = [this]() { if (TabData* t = get_current_tab()) t->editor->take_focus(); };
    run_pane_->hooks.activate = [this](const std::string& line) { open_output_location(line); };
    run_pane_->set_font(font_regular_, std::max(8, font_size_ - 1));

    status_bar_ = new StatusBar(0, height - STATUS_HEIGHT, width, STATUS_HEIGHT);
    status_bar_->on_click = [this](int seg) { status_clicked(seg); };

    find_bar_ = new FindBar();       // floats over the editor; the switcher and palette are above it
    find_bar_->hooks.editor = [this]() -> CodeEditor* {
        TabData* t = get_current_tab();
        return t ? static_cast<CodeEditor*>(t->editor) : nullptr;
    };
    find_bar_->hooks.message = [this](const std::string& m) { set_status_message(m); };
    find_bar_->hooks.all_editors = [this]() {
        std::vector<CodeEditor*> eds;
        for (size_t i = 0; i < open_tabs_.size(); ++i) eds.push_back(static_cast<CodeEditor*>(open_tabs_[i]->editor));
        return eds;
    };
    find_bar_->hooks.closed = [this]() { if (TabData* t = get_current_tab()) t->editor->take_focus(); };
    switcher_ = new TabSwitcher();   // last children, so they are drawn on top
    ac_popup_ = new CompletionPopup();
    ac_popup_->on_accept = [this](const std::string& w) { ac_accept(w); };
    palette_ = new Palette();

    end();
    resizable(tabs_);
    setup_palette();
    if (!sidebar_visible_) { sidebar_header_->hide(); file_browser_->hide(); }

    Fl::add_timeout(0.5, poll_commands_cb, this);
    Fl::add_timeout(1.0, external_change_cb, this);
    if (recovery_enabled_) Fl::add_timeout(recovery_interval_, recovery_cb, this);
    if (!font_found) set_status_message("Font \"" + font_name_ + "\" not found, using the default font");
    else if (!ui_font_found) set_status_message("Interface font \"" + ui_font_name_ + "\" not found, using the default");

    int icon_w = 32, icon_h = 32;
    uchar* icon_pixels = new uchar[icon_w * icon_h * 4];
    for (int y = 0; y < icon_h; ++y) {
        for (int x = 0; x < icon_w; ++x) {
            int idx = (y * icon_w + x) * 4;
            bool inside_card = (x >= 4 && x <= 27 && y >= 2 && y <= 29);
            if (inside_card) {
                icon_pixels[idx] = 40;
                icon_pixels[idx+1] = 44;
                icon_pixels[idx+2] = 52;
                icon_pixels[idx+3] = 255;

                if (y >= 5 && y <= 7 && x >= 8 && x <= 23) {
                    icon_pixels[idx] = 97;   icon_pixels[idx+1] = 175; icon_pixels[idx+2] = 239;
                }
                else if (y >= 11 && y <= 12 && x >= 8 && x <= 20) {
                    icon_pixels[idx] = 198;  icon_pixels[idx+1] = 120; icon_pixels[idx+2] = 221;
                }
                else if (y >= 15 && y <= 16 && x >= 8 && x <= 24) {
                    icon_pixels[idx] = 152;  icon_pixels[idx+1] = 195; icon_pixels[idx+2] = 121;
                }
                else if (y >= 19 && y <= 20 && x >= 8 && x <= 16) {
                    icon_pixels[idx] = 209;  icon_pixels[idx+1] = 154; icon_pixels[idx+2] = 102;
                }
            } else {
                icon_pixels[idx] = 0;
                icon_pixels[idx+1] = 0;
                icon_pixels[idx+2] = 0;
                icon_pixels[idx+3] = 0;
            }
        }
    }
    Fl_RGB_Image* app_icon = new Fl_RGB_Image(icon_pixels, icon_w, icon_h, 4);
    icon(app_icon);
}

TextEditorApp::~TextEditorApp() {
    Fl::remove_timeout(poll_commands_cb, this);
    Fl::remove_timeout(external_change_cb, this);
    Fl::remove_timeout(recovery_cb, this);
    Fl::remove_timeout(run_poll_cb, this);
    Fl::remove_timeout(symbols_timeout_cb, this);
    Fl::remove_timeout(ac_timeout_cb, this);
    for (size_t i = 0; i < open_tabs_.size(); ++i) Fl::remove_timeout(restyle_timeout_cb, open_tabs_[i]);
    save_session();
    std::remove(get_lock_file_path().c_str());
    std::remove(get_command_file_path().c_str());
}

// ---------------------------------------------------------------------------
// session
// ---------------------------------------------------------------------------

void TextEditorApp::save_session() {
    Settings& st = session_.settings;
    st.set_int("font_size", font_size_);
    st.set("font_name", font_name_);
    st.set("theme", dark_theme_ ? "dark" : "light");
    if (!st.has("dark_scheme")) st.set("dark_scheme", ColorSchemes::fallback(true)->id);     // visible in the file, easy to edit
    if (!st.has("light_scheme")) st.set("light_scheme", ColorSchemes::fallback(false)->id);
    st.set_int("sidebar_width", sidebar_w_);
    st.set_int("sidebar", sidebar_visible_ ? 1 : 0);
    st.set_int("indent_guides", show_guides_ ? 1 : 0);
    st.set_int("line_marker", show_line_marker_ ? 1 : 0);
    st.set_int("bracket_match", match_brackets_ ? 1 : 0);
    st.set_int("italics", italics_ ? 1 : 0);
    st.set_int("run_height", run_h_);
    st.set_int("symbols", symbols_on_ ? 1 : 0);
    st.set_int("symbols_collapsed", symbols_collapsed_ ? 1 : 0);
    st.set_int("symbols_height", sym_h_);
    st.set_int("autocomplete", autocomplete_on_ ? 1 : 0);
    st.set_int("autopair", autopair_on_ ? 1 : 0);
    session_.set_window(x(), y(), w(), h());

    TabData* current = get_current_tab();
    st.set("active_file", (current && !current->is_untitled) ? current->filepath : std::string());
    session_.recent_files.clear();
    for (size_t i = 0; i < open_tabs_.size(); ++i)
        if (!open_tabs_[i]->is_untitled && !open_tabs_[i]->filepath.empty()) session_.recent_files.push_back(open_tabs_[i]->filepath);

    if (session_.save(get_session_file_path())) std::remove(home_file(".flitpad_config").c_str());   // folded into [settings]
}

void TextEditorApp::load_session() {
    int wx, wy, ww, wh;
    if (session_.get_window(wx, wy, ww, wh)) resize(wx, wy, ww, wh);

    std::string active_path = session_.settings.get("active_file");
    if (!active_path.empty()) active_path = canonical_path(active_path);
    std::vector<std::string> restored;

    for (size_t i = 0; i < session_.recent_files.size(); ++i) {
        const std::string id = canonical_path(session_.recent_files[i]);
        std::ifstream check(id.c_str(), std::ios::binary);
        if (!check.is_open()) continue;     // deleted or moved since last time
        check.close();

        open_file(id, false);
        for (size_t k = 0; k < open_tabs_.size(); ++k) {
            if (open_tabs_[k]->filepath == id) { restored.push_back(id); break; }
        }
    }

    std::string target;
    for (size_t i = 0; i < restored.size(); ++i) {
        if (restored[i] == active_path) { target = restored[i]; break; }
    }
    if (target.empty() && !restored.empty()) target = restored.front();

    if (!target.empty()) {
        for (size_t i = 0; i < open_tabs_.size(); ++i) {
            if (open_tabs_[i]->filepath == target) {
                tabs_->value(open_tabs_[i]->group);
                open_tabs_[i]->editor->take_focus();
                break;
            }
        }
        size_t slash = target.find_last_of("/\\");
        std::string dir;
        if (slash == std::string::npos) dir = ".";
        else if (slash == 0) dir = target.substr(0, 1);
        else dir = target.substr(0, slash);
        set_current_dir(dir);
    }

    layout();
    update_status_bar();
    if (recovery_enabled_) recover_unsaved();   // last, so its message is not overwritten
    redraw();
}

// ---------------------------------------------------------------------------
// tabs
// ---------------------------------------------------------------------------

TabData* TextEditorApp::get_current_tab() {
    Fl_Widget* current = tabs_->value();
    if (!current) return nullptr;
    for (size_t i = 0; i < open_tabs_.size(); ++i)
        if (open_tabs_[i]->group == current) return open_tabs_[i];
    return nullptr;
}

TabData* TextEditorApp::tab_for_editor(Fl_Text_Editor* editor) {
    for (size_t i = 0; i < open_tabs_.size(); ++i)
        if (open_tabs_[i]->editor == editor) return open_tabs_[i];
    return nullptr;
}

TabData* TextEditorApp::tab_for_group(Fl_Widget* group) {
    for (size_t i = 0; i < open_tabs_.size(); ++i)
        if (open_tabs_[i]->group == group) return open_tabs_[i];
    return nullptr;
}

void TextEditorApp::configure_editor(TabData* tab) {
    bool wrap = (tab->language == "Markdown" || tab->language == "Plain Text");
    if (tab->wrap_override == 1) wrap = true;
    else if (tab->wrap_override == 2) wrap = false;
    tab->wrapped = wrap;
    tab->editor->wrap_mode(wrap ? Fl_Text_Display::WRAP_AT_BOUNDS : Fl_Text_Display::WRAP_NONE, 0);
}

// Re-detect the language after the file name changed (rename / save as).
void TextEditorApp::apply_language(TabData* tab) {
    int len = std::min(tab->buffer->length(), 512);
    tab->language = Highlighter::detect_language(tab->filename, buffer_range(tab->buffer, 0, len));
    configure_editor(tab);
    restyle_tab(tab);
    if (symbols_ && tab == get_current_tab()) schedule_symbols();
}

TabData* TextEditorApp::create_tab(const std::string& path, const std::string& name, const std::string& content,
                                   bool untitled, bool crlf) {
    Fl_Color editor_bg = Theme::editor_bg();
    Fl_Color editor_text = Theme::text_strong();
    Fl_Color cursor_color = Theme::cursor();
    Fl_Color select_color = Theme::selection();

    // The page fills the tab widget below the tab bar, and the editor fills the page:
    // no inner border, so the scrollbar sits on the window's right edge.
    const int px = tabs_->x(), py = tabs_->y() + CustomTabs::BAR_HEIGHT;
    const int pw = tabs_->w(), ph = tabs_->h() - CustomTabs::BAR_HEIGHT;

    tabs_->begin();
    Fl_Group* grp = new Fl_Group(px, py, pw, ph);
    grp->copy_label(name.c_str());
    grp->color(Theme::window_bg());

    Fl_Text_Editor* editor = new CodeEditor(px, py, pw, ph);
    editor->box(FL_FLAT_BOX);
    editor->linenumber_width(static_cast<int>(font_size_ * 3.3));
    editor->linenumber_size(std::max(8, font_size_ - 3));
    editor->linenumber_fgcolor(Theme::line_number_fg());
    editor->linenumber_bgcolor(Theme::line_number_bg());

    Fl_Text_Buffer* textbuf = new Fl_Text_Buffer();
    Fl_Text_Buffer* stylebuf = new Fl_Text_Buffer();

    editor->buffer(textbuf);
    textbuf->tab_distance(TAB_WIDTH);

    editor->color(editor_bg);
    editor->textcolor(editor_text);
    editor->textfont(font_regular_);
    editor->textsize(font_size_);
    editor->cursor_color(cursor_color);
    editor->cursor_style(Fl_Text_Editor::NORMAL_CURSOR);
    editor->show_cursor();
    editor->selection_color(select_color);

    CodeEditor* code = static_cast<CodeEditor*>(editor);
    code->on_drop = [this](const std::string& dropped) { return open_dropped(dropped); };
    code->on_zoom = [this](int delta) { set_font_size(font_size_ + delta); };
    // the completion list takes its keys before the editor sees them, and follows the caret afterwards
    code->key_filter = [this]() {
        const int k = Fl::event_key(), st = Fl::event_state();
        if ((st & FL_CTRL) && !(st & (FL_ALT | FL_META))) {   // Ctrl+Z undo, Ctrl+Y / Ctrl+Shift+Z redo
            if (k == 'z' && !(st & FL_SHIFT)) { undo_redo(false); return true; }
            if (k == 'y' || (k == 'z' && (st & FL_SHIFT))) { undo_redo(true); return true; }
            if (k == '/' && !(st & FL_SHIFT)) { toggle_comment(); return true; }   // FLTK binds Ctrl+/ to "select all"
        }
        if (ac_popup_ && ac_popup_->visible() && ac_key(k, st)) return true;
        return editor_key(k, st);
    };
    code->on_caret = [this]() { update_status_bar(); if (ac_popup_ && ac_popup_->visible()) ac_after_key(); };
    code->guides = show_guides_;
    code->line_marker = show_line_marker_;
    code->bracket_match = match_brackets_;
    editor->add_key_binding(FL_Enter, FL_TEXT_EDITOR_ANY_STATE, kf_smart_enter);
    editor->add_key_binding(FL_KP_Enter, FL_TEXT_EDITOR_ANY_STATE, kf_smart_enter);
    editor->add_key_binding(FL_Tab, 0, kf_tab);
    editor->add_key_binding(FL_Tab, FL_SHIFT, kf_shift_tab);

    textbuf->text(content.c_str());
    stylebuf->text(std::string(static_cast<size_t>(textbuf->length()), 'A').c_str());

    TabData* tab = new TabData();
    tab->group = grp;
    tab->editor = editor;
    tab->buffer = textbuf;
    tab->style_buffer = stylebuf;
    tab->filepath = path;
    tab->filename = name;
    tab->is_modified = untitled;
    tab->is_untitled = untitled;
    tab->crlf = crlf;
    tab->tabs = tabs_;
    tab->language = Highlighter::detect_language(name, content.substr(0, 512));

    editor->highlight_data(stylebuf, style_table_, STYLE_COUNT, 'A', 0, 0);
    configure_editor(tab);
    restyle_tab(tab);

    textbuf->canUndo(0);   // the tab keeps its own undo steps (UndoStack)
    textbuf->add_modify_callback(style_update_cb, tab);
    textbuf->add_modify_callback(buffer_modified_cb, tab);

    grp->resizable(editor);
    grp->end();
    tabs_->end();

    open_tabs_.push_back(tab);
    tabs_->value(grp);
    update_tab_label(tab);
    return tab;
}

void TextEditorApp::destroy_tab(TabData* tab) {
    size_t idx = 0;
    for (; idx < open_tabs_.size(); ++idx)
        if (open_tabs_[idx] == tab) break;
    if (idx == open_tabs_.size()) return;

    Fl::remove_timeout(restyle_timeout_cb, tab);
    recovery_clear(tab);
    if (find_bar_) find_bar_->detach(static_cast<CodeEditor*>(tab->editor));
    tabs_->remove(tab->group);
    if (symbols_tab_ == tab) symbols_tab_ = nullptr;   // the list belongs to a tab that is going away
    delete tab->group;  // also destroys the editor; the buffers must outlive it
    delete tab->buffer;
    delete tab->style_buffer;
    delete tab;
    open_tabs_.erase(open_tabs_.begin() + idx);

    if (!open_tabs_.empty()) {
        size_t next = std::min(idx, open_tabs_.size() - 1);
        tabs_->value(open_tabs_[next]->group);
        open_tabs_[next]->editor->take_focus();
    }
    update_status_bar();
    redraw();
}

bool TextEditorApp::close_tab(TabData* tab) {
    if (!tab) return true;
    if (tab->is_modified) {
        tabs_->value(tab->group);
        const int choice = Dialogs::choice(this, "Unsaved changes", tab->filename + " has unsaved changes.\nSave them before closing?",
                                           {"Don't Save", "Cancel", "Save"}, 2, 1, 0);
        if (choice == 1) return false;
        if (choice == 2 && !save_tab(tab)) return false;
    }
    destroy_tab(tab);
    return true;
}

void TextEditorApp::close_current_tab() { close_tab(get_current_tab()); }

struct CloseRequest {
    TextEditorApp* app;
    Fl_Widget* group;
};

// Middle-click arrives from inside Fl_Tabs::handle(); closing the tab there would
// delete the widget being handled, so do it from the event loop instead.
void TextEditorApp::schedule_close(Fl_Widget* group) {
    CloseRequest* req = new CloseRequest();
    req->app = this;
    req->group = group;
    Fl::add_timeout(0.0, deferred_close_cb, req);
}

void TextEditorApp::deferred_close_cb(void* data) {
    CloseRequest* req = static_cast<CloseRequest*>(data);
    for (size_t i = 0; i < req->app->open_tabs_.size(); ++i) {
        if (req->app->open_tabs_[i]->group == req->group) {
            req->app->close_tab(req->app->open_tabs_[i]);
            break;
        }
    }
    delete req;
}

void TextEditorApp::try_quit() {
    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        TabData* tab = open_tabs_[i];
        if (tab->is_modified) {
            tabs_->value(tab->group);
            const int choice = Dialogs::choice(this, "Unsaved changes", tab->filename + " has unsaved changes.\nSave them before quitting?",
                                               {"Don't Save", "Cancel", "Save"}, 2, 1, 0);
            if (choice == 1) return;
            if (choice == 2 && !save_tab(tab)) return;
        }
    }
    // Everything was saved or knowingly discarded: nothing to recover on the next start.
    Fl::remove_timeout(recovery_cb, this);
    Fl::remove_timeout(run_poll_cb, this);
    runner_.stop();
    Recovery::remove_all(recovery_dir_);
    hide();
}

// ---------------------------------------------------------------------------
// open / save
// ---------------------------------------------------------------------------

// A path is "in use" if another open tab has it or a file of that name exists.
bool TextEditorApp::path_in_use(const std::string& path, const TabData* ignore) {
    const std::string id = canonical_path(path);
    for (size_t i = 0; i < open_tabs_.size(); ++i)
        if (open_tabs_[i] != ignore && open_tabs_[i]->filepath == id) return true;
    std::FILE* f = std::fopen(id.c_str(), "rb");
    if (f) { std::fclose(f); return true; }
    return false;
}

void TextEditorApp::new_file() {
    const std::string name = PathUtil::unique_name("untitled", [this](const std::string& n) {
        return path_in_use(join_path(current_dir_, n), nullptr);
    });
    TabData* tab = create_tab(canonical_path(join_path(current_dir_, name)), name, "", true, false);
    tab->editor->take_focus();
    update_status_bar();
    redraw();
}

void TextEditorApp::open_file(const std::string& path) { open_file(path, true); }

void TextEditorApp::open_file(const std::string& path, bool focus_editor) {
    const std::string shown_path = get_absolute_path(path);   // as spelled; used for the tab title
    std::string abs_path = canonical_path(path);              // identity; used for dedupe and saving

    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        if (open_tabs_[i]->filepath == abs_path) {
            tabs_->value(open_tabs_[i]->group);
            if (focus_editor) open_tabs_[i]->editor->take_focus();
            show_sidebar_folder_of(open_tabs_[i]);
            update_status_bar();
            return;
        }
    }

    std::string content, error, encoding;
    bool crlf = false;
    if (!TextFile::read(abs_path, content, crlf, encoding, error)) {
        Dialogs::alert(this, error);
        return;
    }

    size_t last_slash = shown_path.find_last_of("/\\");
    std::string fname = (last_slash == std::string::npos) ? shown_path : shown_path.substr(last_slash + 1);

    TabData* tab = create_tab(abs_path, fname, content, false, crlf);
    tab->encoding = encoding;
    tab->mtime = TextFile::modified_time(abs_path);
    if (focus_editor) { tab->editor->take_focus(); RecentFiles::add(abs_path); }   // not for files restored at start-up
    show_sidebar_folder_of(tab);
    update_status_bar();
    if (encoding != Encoding::UTF8 && encoding != Encoding::UTF8_BOM && focus_editor)   // a guess: say so, and where to change it
        set_status_message("Opened as " + encoding + ". Wrong letters? Click the encoding in the status bar to reopen it as another.");
    redraw();
}

// The sidebar lists the folder of the file being edited (switching tabs does the same).
void TextEditorApp::show_sidebar_folder_of(const TabData* tab) {
    if (!tab || tab->is_untitled) return;
    const size_t slash = tab->filepath.find_last_of("/\\");
    if (slash == std::string::npos) return;
    const std::string dir = tab->filepath.substr(0, slash == 0 ? 1 : slash);
    if (!dir.empty() && canonical_path(dir) != canonical_path(current_dir_)) set_current_dir(dir);
}

void TextEditorApp::open_file_dialog() {
    std::vector<std::string> files;
    if (!FileChooser::run(this, FileChooser::OPEN_FILES, "Open File", current_dir_, "", files)) return;
    for (size_t i = 0; i < files.size(); ++i) open_file(files[i]);
}

bool TextEditorApp::write_tab_to_disk(TabData* tab) {
    std::string error;
    if (!TextFile::write(tab->filepath, buffer_range(tab->buffer, 0, tab->buffer->length()), tab->crlf, tab->encoding, error)) {
        Dialogs::alert(this, error);
        return false;
    }
    tab->mtime = TextFile::modified_time(tab->filepath);   // our own write must not look like an outside change
    tab->is_modified = false;
    tab->recovery_dirty = false;
    recovery_clear(tab);   // what is on disk now is newer than any snapshot
    update_tab_label(tab);
    if (file_browser_) load_directory(current_dir_);
    RecentFiles::add(tab->filepath);   // the desktop's recently-used list, which other editors and file dialogs share
    return true;
}

// A new file is saved under the name it already has, in the directory it was
// created in; no dialog (Save As is still there for choosing). Only if that name
// was taken in the meantime does it get the next free one, so nothing is overwritten.
bool TextEditorApp::save_tab(TabData* tab) {
    if (!tab) return true;
    if (!tab->is_untitled) return write_tab_to_disk(tab);

    const size_t slash = tab->filepath.find_last_of("/\\");
    const std::string dir = (slash == std::string::npos) ? current_dir_ : tab->filepath.substr(0, slash == 0 ? 1 : slash);
    const std::string wanted = tab->filename;
    const std::string name = PathUtil::unique_name(wanted, [&](const std::string& n) {
        return path_in_use(join_path(dir, n), tab);
    });

    const std::string old_path = tab->filepath, old_name = tab->filename;
    tab->filename = name;
    tab->filepath = canonical_path(join_path(dir, name));
    tab->is_untitled = false;
    if (!write_tab_to_disk(tab)) {
        tab->filename = old_name;
        tab->filepath = old_path;
        tab->is_untitled = true;
        update_tab_label(tab);
        return false;
    }
    apply_language(tab);
    update_status_bar();
    if (name != wanted) set_status_message("\"" + wanted + "\" already exists, saved as \"" + name + "\"");
    return true;
}

bool TextEditorApp::save_tab_as(TabData* tab) {
    if (!tab) return true;
    std::vector<std::string> picked;
    std::string start_dir = current_dir_;
    const size_t dir_slash = tab->filepath.find_last_of('/');
    if (dir_slash != std::string::npos && dir_slash > 0) start_dir = tab->filepath.substr(0, dir_slash);
    if (!FileChooser::run(this, FileChooser::SAVE_FILE, "Save As", start_dir, tab->filename, picked)) return false;
    const std::string chosen = picked[0];

    std::string path = canonical_path(chosen);
    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        if (open_tabs_[i] != tab && open_tabs_[i]->filepath == path) {
            Dialogs::alert(this, path + " is already open in another tab.");
            return false;
        }
    }

    std::string old_path = tab->filepath;
    bool old_untitled = tab->is_untitled;
    tab->filepath = path;
    size_t slash = path.find_last_of("/\\");
    tab->filename = (slash == std::string::npos) ? path : path.substr(slash + 1);
    tab->is_untitled = false;
    if (!write_tab_to_disk(tab)) {
        tab->filepath = old_path;
        tab->is_untitled = old_untitled;
        return false;
    }
    apply_language(tab);
    if (slash != std::string::npos && slash > 0 && path.substr(0, slash) != canonical_path(current_dir_))
        set_current_dir(path.substr(0, slash));
    update_status_bar();
    return true;
}

void TextEditorApp::save_current_file() {
    TabData* tab = get_current_tab();
    if (tab) save_tab(tab);
}

void TextEditorApp::save_current_file_as() {
    TabData* tab = get_current_tab();
    if (tab) save_tab_as(tab);
}

// ---------------------------------------------------------------------------
// find / replace
// ---------------------------------------------------------------------------

void TextEditorApp::show_find_bar(bool replace_mode) {
    if (!find_bar_) return;
    if (palette_) palette_->close();
    if (switcher_) switcher_->close();
    find_bar_->open(replace_mode);
}

// F3 / Shift+F3: the next / previous match of the find bar's text, also with the bar closed
void TextEditorApp::find_again(bool backwards) {
    if (find_bar_) find_bar_->find_again(backwards);
}

// ---------------------------------------------------------------------------
// editing commands
// ---------------------------------------------------------------------------

void TextEditorApp::goto_line() { show_palette(":"); }

// Whole-line range covered by the selection (or by the caret's line).
static void selection_lines(TabData* tab, int& line_a, int& line_b, bool& has_sel) {
    Fl_Text_Buffer* buf = tab->buffer;
    int s = 0, e = 0;
    has_sel = buf->selection_position(&s, &e) != 0 && e > s;
    if (!has_sel) s = e = tab->editor->insert_position();
    else if (buf->byte_at(e - 1) == '\n') --e;  // a selection that ends at a line start doesn't include that line
    line_a = buf->line_start(s);
    line_b = buf->line_end(e);
}

void TextEditorApp::toggle_comment() {
    TabData* tab = get_current_tab();
    if (!tab) return;
    int a, b;
    bool has_sel;
    selection_lines(tab, a, b, has_sel);

    std::string block = buffer_range(tab->buffer, a, b), out;
    if (!EditHelpers::toggle_line_comments(tab->language, block, out)) {
        set_status_message("No line-comment syntax for " + tab->language);
        return;
    }
    int cursor = tab->editor->insert_position();
    tab->buffer->replace(a, b, out.c_str());
    if (has_sel) {
        tab->buffer->select(a, a + static_cast<int>(out.size()));
        tab->editor->insert_position(a + static_cast<int>(out.size()));
    } else {
        int delta = static_cast<int>(out.size()) - static_cast<int>(block.size());
        tab->editor->insert_position(std::max(a, cursor + delta));
    }
    tab->editor->show_insert_position();
}

typedef EditHelpers::RegionEdit (*LineCommand)(const std::string&, int, int, int, bool);

static void apply_region_edit(TabData* tab, const EditHelpers::RegionEdit& r) {
    if (!r.valid) return;
    tab->buffer->unselect();
    tab->buffer->replace(r.start, r.end, r.text.c_str());
    if (r.sel_start >= 0) tab->buffer->select(r.sel_start, r.sel_end);
    tab->editor->insert_position(r.cursor);
    tab->editor->show_insert_position();
}

static void run_line_command(TabData* tab, LineCommand cmd) {
    Fl_Text_Buffer* buf = tab->buffer;
    int s = 0, e = 0;
    bool has_sel = buf->selection_position(&s, &e) != 0 && e > s;
    if (!has_sel) s = e = tab->editor->insert_position();
    apply_region_edit(tab, cmd(buffer_range(buf, 0, buf->length()), s, e, tab->editor->insert_position(), has_sel));
}

static EditHelpers::RegionEdit move_up_cmd(const std::string& d, int s, int e, int c, bool h) { return EditHelpers::move_lines(d, s, e, c, h, true); }
static EditHelpers::RegionEdit move_down_cmd(const std::string& d, int s, int e, int c, bool h) { return EditHelpers::move_lines(d, s, e, c, h, false); }

// ---------------------------------------------------------------------------
// more editing commands: transforms, auto-pairing, word deletion
// ---------------------------------------------------------------------------

namespace {
enum EditCommand {
    EC_TRIM = 1, EC_TABS_TO_SPACES, EC_SPACES_TO_TABS, EC_SORT_ASC, EC_SORT_DESC, EC_UNIQUE,
    EC_UPPER, EC_LOWER, EC_TITLE, EC_JOIN, EC_OPEN_BELOW, EC_OPEN_ABOVE, EC_SELECT_LINE, EC_MATCH_BRACKET
};
}

// Replace buf[a, a + before.size()) by `after`, keeping the caret and undo local to what changed.
static bool replace_with_diff(TabData* tab, int a, const std::string& before, const std::string& after) {
    EditHelpers::RegionEdit r = EditHelpers::diff_edit(before, after, tab->editor->insert_position() - a);
    if (!r.valid) return false;
    r.start += a;
    r.end += a;
    r.cursor += a;
    apply_region_edit(tab, r);
    return true;
}

void TextEditorApp::edit_command(int id) {
    TabData* tab = get_current_tab();
    if (!tab) return;
    Fl_Text_Buffer* buf = tab->buffer;
    ac_close();

    switch (id) {
        case EC_TRIM: case EC_TABS_TO_SPACES: case EC_SPACES_TO_TABS: {
            const std::string doc = buffer_range(buf, 0, buf->length());
            std::string out = id == EC_TRIM ? EditHelpers::trim_trailing_whitespace(doc)
                            : id == EC_TABS_TO_SPACES ? EditHelpers::indentation_to_spaces(doc, TAB_WIDTH)
                                                      : EditHelpers::indentation_to_tabs(doc, TAB_WIDTH);
            if (!replace_with_diff(tab, 0, doc, out)) { set_status_message("Nothing to change"); return; }
            set_status_message(id == EC_TRIM ? "Trailing whitespace removed" : id == EC_TABS_TO_SPACES ? "Indentation converted to spaces" : "Indentation converted to tabs");
            break;
        }
        case EC_SORT_ASC: case EC_SORT_DESC: case EC_UNIQUE: {
            int a, b;
            bool has_sel;
            selection_lines(tab, a, b, has_sel);
            if (!has_sel) { a = 0; b = buf->length(); }
            const std::string block = buffer_range(buf, a, b);
            const std::string out = id == EC_UNIQUE ? EditHelpers::unique_lines(block) : EditHelpers::sort_lines(block, id == EC_SORT_DESC);
            if (!replace_with_diff(tab, a, block, out)) { set_status_message("Nothing to change"); return; }
            if (has_sel) buf->select(a, a + static_cast<int>(out.size()));
            set_status_message(id == EC_UNIQUE ? "Duplicate lines removed" : "Lines sorted");
            break;
        }
        case EC_UPPER: case EC_LOWER: case EC_TITLE: {
            int a = 0, b = 0;
            const bool has_sel = buf->selection_position(&a, &b) != 0 && b > a;
            if (!has_sel) {                                   // no selection: the word at the caret
                a = b = tab->editor->insert_position();
                while (a > 0 && (std::isalnum(static_cast<unsigned char>(buf->byte_at(a - 1))) || buf->byte_at(a - 1) == '_')) --a;
                while (b < buf->length() && (std::isalnum(static_cast<unsigned char>(buf->byte_at(b))) || buf->byte_at(b) == '_')) ++b;
                if (a == b) { set_status_message("Select some text first"); return; }
            }
            const std::string text = buffer_range(buf, a, b);
            const std::string out = EditHelpers::change_case(text, id == EC_UPPER ? EditHelpers::CASE_UPPER : id == EC_LOWER ? EditHelpers::CASE_LOWER : EditHelpers::CASE_TITLE);
            const int cursor = tab->editor->insert_position();
            if (!replace_with_diff(tab, a, text, out)) return;
            if (has_sel) buf->select(a, b);
            tab->editor->insert_position(cursor);
            break;
        }
        case EC_JOIN: {
            const int before_len = buf->length();
            run_line_command(tab, EditHelpers::join_selected_lines);
            if (buf->length() == before_len) set_status_message("Nothing to join");
            break;
        }
        case EC_OPEN_BELOW: case EC_OPEN_ABOVE: {
            const int pos = tab->editor->insert_position();
            const int a = std::max(0, pos - 2000), b = std::min(buf->length(), pos + 2000);   // the caret's line is all that matters
            const std::string win = buffer_range(buf, buf->line_start(a), buf->line_end(b));
            const int base = buf->line_start(a);
            EditHelpers::RegionEdit r = EditHelpers::open_line(tab->language, win, pos - base, id == EC_OPEN_BELOW, TAB_WIDTH);
            r.start += base; r.end += base; r.cursor += base;
            apply_region_edit(tab, r);
            break;
        }
        case EC_SELECT_LINE: {
            int s = 0, e = 0;
            const bool had = buf->selection_position(&s, &e) != 0 && e > s;
            int a = buf->line_start(had ? s : tab->editor->insert_position());
            int b = buf->line_end(had ? e : tab->editor->insert_position());   // e is the start of the next line after a full-line selection
            if (b < buf->length()) ++b;                      // include the line break: repeating extends the selection
            buf->select(a, b);
            tab->editor->insert_position(b);
            tab->editor->show_insert_position();
            break;
        }
        case EC_MATCH_BRACKET: {
            const int pos = tab->editor->insert_position();
            int target = static_cast<CodeEditor*>(tab->editor)->matching_bracket();
            if (target < 0) { set_status_message("No bracket next to the caret"); return; }
            if (target > pos) ++target;                  // forward: land after the closing bracket
            buf->unselect();
            tab->editor->insert_position(target);
            tab->editor->show_insert_position();
            break;
        }
        default: return;
    }
    static_cast<CodeEditor*>(tab->editor)->refresh_overlays();
    update_status_bar();
}

bool TextEditorApp::editor_key(int key, int state) {
    TabData* tab = get_current_tab();
    if (!tab || Fl::focus() != tab->editor) return false;
    Fl_Text_Buffer* buf = tab->buffer;
    Fl_Text_Editor* ed = tab->editor;
    const bool ctrl = (state & FL_CTRL) != 0, alt = (state & FL_ALT) != 0, shift = (state & FL_SHIFT) != 0, meta = (state & FL_META) != 0;
    if (meta) return false;
    int s = 0, e = 0;
    const bool has_sel = buf->selection_position(&s, &e) != 0 && e > s;

    // Ctrl+Enter / Ctrl+Shift+Enter: open a line below / above
    if (ctrl && !alt && (key == FL_Enter || key == FL_KP_Enter)) { edit_command(shift ? EC_OPEN_ABOVE : EC_OPEN_BELOW); return true; }

    // Ctrl+Backspace / Ctrl+Delete: delete a word
    if (ctrl && !alt && !shift && !has_sel && (key == FL_BackSpace || key == FL_Delete)) {
        ac_close();
        const int pos = ed->insert_position();
        const int a = std::max(0, pos - 256), b = std::min(buf->length(), pos + 256);
        const std::string win = buffer_range(buf, a, b);
        const int from = key == FL_BackSpace ? EditHelpers::word_left(win, pos - a) + a : pos;
        const int to = key == FL_BackSpace ? pos : EditHelpers::word_right(win, pos - a) + a;
        if (to > from) {
            buf->remove(from, to);
            ed->insert_position(from);
            ed->show_insert_position();
            static_cast<CodeEditor*>(ed)->refresh_overlays();
            update_status_bar();
        }
        return true;
    }

    // Backspace inside an empty pair: remove both characters
    if (key == FL_BackSpace && !ctrl && !alt && !has_sel && autopair_on_) {
        const int pos = ed->insert_position();
        if (pos > 0 && pos < buf->length() && EditHelpers::is_empty_pair(buf->byte_at(pos - 1), buf->byte_at(pos))) {
            ac_close();
            buf->remove(pos - 1, pos + 1);
            ed->insert_position(pos - 1);
            static_cast<CodeEditor*>(ed)->refresh_overlays();
            update_status_bar();
            return true;
        }
        return false;
    }

    // typing an opening bracket / quote, or the closer that is already there
    // (AltGr produces Ctrl+Alt on some systems, so only a bare Ctrl is a shortcut)
    if (autopair_on_ && !(ctrl && !alt) && Fl::event_length() == 1 && Fl::event_text()) {
        const char typed = Fl::event_text()[0];
        if (!std::strchr("([{)]}\"'`", typed) || typed == 0) return false;
        const int pos = has_sel ? s : ed->insert_position();
        const char prev = pos > 0 ? buf->byte_at(pos - 1) : 0;
        const char next = (has_sel ? e : pos) < buf->length() ? buf->byte_at(has_sel ? e : pos) : 0;
        const EditHelpers::PairAction act = EditHelpers::auto_pair(tab->language, prev, next, typed, has_sel);
        if (act == EditHelpers::PAIR_NONE) return false;
        ac_close();
        const std::string closer(1, EditHelpers::closer_of(typed));
        if (act == EditHelpers::PAIR_OVERTYPE) {
            ed->insert_position(pos + 1);
        } else if (act == EditHelpers::PAIR_INSERT) {
            buf->insert(pos, (std::string(1, typed) + closer).c_str());
            ed->insert_position(pos + 1);
        } else {  // wrap the selection
            const std::string inner = buffer_range(buf, s, e);
            buf->unselect();
            buf->replace(s, e, (std::string(1, typed) + inner + closer).c_str());
            buf->select(s + 1, e + 1);
            ed->insert_position(e + 1);
        }
        ed->show_insert_position();
        static_cast<CodeEditor*>(ed)->refresh_overlays();
        update_status_bar();
        return true;
    }
    return false;
}

void TextEditorApp::run_menu_command(int command) {
    TabData* tab = get_current_tab();
    if (!tab) return;
    switch (command) {
        case CMD_UNDO:           undo_redo(false); break;
        case CMD_REDO:           undo_redo(true); break;
        case CMD_CUT:            Fl_Text_Editor::kf_cut(0, tab->editor); break;
        case CMD_COPY:           Fl_Text_Editor::kf_copy(0, tab->editor); break;
        case CMD_PASTE:          Fl_Text_Editor::kf_paste(0, tab->editor); break;
        case CMD_SELECT_ALL:     Fl_Text_Editor::kf_select_all(0, tab->editor); break;
        case CMD_COMMENT:        toggle_comment(); break;
        case CMD_DUPLICATE_LINE: run_line_command(tab, EditHelpers::duplicate_lines); break;
        case CMD_DELETE_LINE:    run_line_command(tab, EditHelpers::delete_lines); break;
        case CMD_LINE_UP:        run_line_command(tab, move_up_cmd); break;
        case CMD_LINE_DOWN:      run_line_command(tab, move_down_cmd); break;
        case CMD_THEME:          choose_theme(); break;
        default: break;
    }
    tab->editor->take_focus();
    update_status_bar();
}

// Right-click menu: only what an editor really needs. Everything else has a shortcut.
void TextEditorApp::show_context_menu() {
    TabData* tab = get_current_tab();
    if (!tab) return;

    const bool has_sel = tab->buffer->selected() != 0;
    const bool can_comment = !Highlighter::line_comment_prefix(tab->language).empty();
    static const int commands[] = {CMD_UNDO, CMD_REDO, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_SELECT_ALL, CMD_COMMENT, CMD_THEME};
    std::vector<Dialogs::MenuItem> items;
    items.push_back(Dialogs::MenuItem("Undo", "Ctrl+Z", tab->undo.can_undo()));
    items.push_back(Dialogs::MenuItem("Redo", "Ctrl+Y", tab->undo.can_redo(), true));
    items.push_back(Dialogs::MenuItem("Cut", "Ctrl+X", has_sel));
    items.push_back(Dialogs::MenuItem("Copy", "Ctrl+C", has_sel));
    items.push_back(Dialogs::MenuItem("Paste", "Ctrl+V"));
    items.push_back(Dialogs::MenuItem("Select All", "Ctrl+A", true, true));
    items.push_back(Dialogs::MenuItem("Toggle Comment", "Ctrl+/", can_comment, true));
    items.push_back(Dialogs::MenuItem("Theme..."));
    const int picked = Dialogs::menu(this, Fl::event_x(), Fl::event_y(), items);
    if (picked >= 0) run_menu_command(commands[picked]);
}

static void copy_to_clipboard(const std::string& text) {
    Fl::copy(text.c_str(), static_cast<int>(text.size()), 1);
}

// Sidebar right-click menu. CustomFileBrowser has already selected the item under
// the mouse (without opening it).
void TextEditorApp::show_sidebar_menu() {
    const int line = file_browser_->value();
    std::string selected;
    if (line > 0 && file_browser_->text(line)) selected = file_browser_->text(line);
    const bool has_item = !selected.empty();
    const bool is_parent = (selected == ".." || selected == "../");
    const bool real = has_item && !is_parent;
    std::vector<Dialogs::MenuItem> items;
    items.push_back(Dialogs::MenuItem("New File...", "", true, true));
    items.push_back(Dialogs::MenuItem("Rename", "F2", real));
    items.push_back(Dialogs::MenuItem("Delete", "Del", real, true));
    items.push_back(Dialogs::MenuItem("Copy Path", "", real));
    items.push_back(Dialogs::MenuItem("Refresh"));
    static const int commands[] = {SB_NEW_FILE, SB_RENAME, SB_DELETE, SB_COPY_PATH, SB_REFRESH};
    const int picked = Dialogs::menu(this, Fl::event_x(), Fl::event_y(), items);
    if (picked < 0) return;
    switch (commands[picked]) {
        case SB_NEW_FILE:  new_file_in_sidebar(); break;
        case SB_RENAME:    rename_selected_file(); break;
        case SB_DELETE:    delete_selected_file(); break;
        case SB_COPY_PATH: copy_to_clipboard(get_absolute_path(join_path(current_dir_, selected))); break;
        case SB_REFRESH:   load_directory(current_dir_); break;
        default: break;
    }
}

struct TabAction {
    TextEditorApp* app;
    Fl_Widget* group;
    int command;
};

// Tab right-click menu. The chosen action runs from the event loop, not from inside
// Fl_Tabs::handle(), because most of them delete tab widgets.
void TextEditorApp::show_tab_menu(Fl_Widget* group) {
    TabData* tab = tab_for_group(group);
    if (!tab) return;
    const bool others = open_tabs_.size() > 1;
    std::vector<Dialogs::MenuItem> items;
    items.push_back(Dialogs::MenuItem("Close", "Ctrl+W"));
    items.push_back(Dialogs::MenuItem("Close Others", "", others));
    items.push_back(Dialogs::MenuItem("Close All", "", true, true));
    items.push_back(Dialogs::MenuItem("Copy Full Path"));
    static const int commands[] = {TAB_CLOSE, TAB_CLOSE_OTHERS, TAB_CLOSE_ALL, TAB_COPY_PATH};
    const int picked = Dialogs::menu(this, Fl::event_x(), Fl::event_y(), items);
    if (picked < 0) return;
    TabAction* action = new TabAction();
    action->app = this;
    action->group = group;
    action->command = commands[picked];
    Fl::add_timeout(0.0, deferred_tab_action_cb, action);
}

void TextEditorApp::deferred_tab_action_cb(void* data) {
    TabAction* action = static_cast<TabAction*>(data);
    TabData* tab = action->app->tab_for_group(action->group);   // may be gone by now
    if (tab) action->app->run_tab_command(tab, action->command);
    delete action;
}

void TextEditorApp::run_tab_command(TabData* tab, int command) {
    switch (command) {
        case TAB_CLOSE:
            close_tab(tab);
            break;
        case TAB_CLOSE_OTHERS:
        case TAB_CLOSE_ALL: {
            const std::vector<TabData*> snapshot = open_tabs_;   // closing edits open_tabs_
            for (size_t i = 0; i < snapshot.size(); ++i) {
                if (command == TAB_CLOSE_OTHERS && snapshot[i] == tab) continue;
                if (!close_tab(snapshot[i])) break;              // Cancel on a prompt stops the rest
            }
            break;
        }
        case TAB_COPY_PATH: copy_to_clipboard(tab->filepath); break;
        default: break;
    }
    update_status_bar();
}

// ---------------------------------------------------------------------------
// theme, fonts
// ---------------------------------------------------------------------------

// The scheme for the current mode. dark_scheme= / light_scheme= in the session file
// choose which one; an unknown (or wrong-mode) name falls back to the default.
const ColorSchemes::Scheme* TextEditorApp::active_scheme() const {
    const ColorSchemes::Scheme* scheme =
        ColorSchemes::find(session_.settings.get(dark_theme_ ? "dark_scheme" : "light_scheme"));
    if (!scheme || scheme->dark != dark_theme_) scheme = ColorSchemes::fallback(dark_theme_);
    return scheme;
}

// Fills the style table from the active scheme and the current fonts. The table is
// shared by every editor, so changing it in place re-colours all of them.
void TextEditorApp::rebuild_style_table() {
    const std::vector<ColorSchemes::StyleSpec> specs = ColorSchemes::style_specs(Theme::scheme());
    for (int i = 0; i < Highlighter::STYLE_COUNT; ++i) {
        const ColorSchemes::StyleSpec& spec = specs[static_cast<size_t>(i)];
        Fl_Font font = font_regular_;
        const bool want_italic = spec.italic && (italics_ || i == Highlighter::ITALIC - 'A');   // markdown *italic* is content, not decoration
        if (spec.bold && want_italic) font = font_bold_italic_;
        else if (spec.bold) font = font_bold_;
        else if (want_italic) font = font_italic_;

        Fl_Text_Editor::Style_Table_Entry& entry = style_table_[i];
        entry.color = Theme::rgb(spec.rgb);
        entry.font = font;
        entry.size = font_size_;
        entry.attr = 0;

        Fl_Text_Editor::Style_Table_Entry& twin = style_table_[i + Highlighter::ICON_STYLE_OFFSET];
        twin = entry;
        twin.font = (icon_font_ >= 0) ? icon_font_ : font_regular_;   // icons: see resolve_icon_font()
    }
}

void TextEditorApp::apply_theme() {
    Theme::set_scheme(active_scheme());
    Theme::apply();
    rebuild_style_table();

    color(Theme::window_bg());
    file_browser_->color(Theme::panel_bg());
    if (symbols_) symbols_->apply_theme();
    file_browser_->selection_color(Theme::panel_bg());
    file_browser_->textcolor(Theme::text());
    sidebar_header_->color(Theme::panel_bg());
    sidebar_header_->labelcolor(Theme::rgb(ColorMath::ensure_contrast(ColorMath::blend(Theme::panel_hex(), Theme::scheme().text, 0.9), Theme::panel_hex())));
    tabs_->color(Theme::window_bg());
    status_bar_->redraw();
    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        TabData* tab = open_tabs_[i];
        tab->group->color(Theme::window_bg());
        Fl_Text_Editor* e = tab->editor;
        e->color(Theme::editor_bg());
        e->textcolor(Theme::text_strong());
        e->cursor_color(Theme::cursor());
        e->selection_color(Theme::selection());
        e->linenumber_fgcolor(Theme::line_number_fg());
        e->linenumber_bgcolor(Theme::line_number_bg());
        e->redraw();
    }
    if (find_bar_) find_bar_->apply_theme();
    if (run_pane_) run_pane_->apply_theme();
    redraw();
}

void TextEditorApp::set_scheme(const ColorSchemes::Scheme* scheme) {
    if (!scheme) return;
    dark_theme_ = scheme->dark;
    session_.settings.set("theme", dark_theme_ ? "dark" : "light");
    session_.settings.set(dark_theme_ ? "dark_scheme" : "light_scheme", scheme->id);
    apply_theme();
}

// "Theme..." dialog: previews each scheme as it is selected; Cancel puts back exactly
// what was set before (including the other mode's remembered scheme).
void TextEditorApp::choose_theme() {
    Settings& st = session_.settings;
    const bool was_dark = dark_theme_;
    const std::string was_theme = st.get("theme", "dark");
    const std::string was_dark_scheme = st.get("dark_scheme", ColorSchemes::fallback(true)->id);
    const std::string was_light_scheme = st.get("light_scheme", ColorSchemes::fallback(false)->id);

    const std::vector<const ColorSchemes::Scheme*>& all = ColorSchemes::all();
    std::vector<Dialogs::MenuItem> rows;
    int current = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        rows.push_back(Dialogs::MenuItem(all[i]->name, all[i]->dark ? "dark" : "light"));
        if (all[i] == &Theme::scheme()) current = static_cast<int>(i);
    }
    const int row = Dialogs::pick(this, "Theme", rows, current,
                                  [this, &all](int i) { set_scheme(all[static_cast<size_t>(i)]); }, "OK");
    const ColorSchemes::Scheme* picked = row >= 0 ? all[static_cast<size_t>(row)] : nullptr;
    if (picked) {
        set_scheme(picked);
        set_status_message(std::string("Theme: ") + picked->name);
        return;
    }
    dark_theme_ = was_dark;
    st.set("theme", was_theme);
    st.set("dark_scheme", was_dark_scheme);
    st.set("light_scheme", was_light_scheme);
    apply_theme();
}

// Lists every installed font face once (FLTK's list is slow-ish, so only on demand:
// for a font_name= other than the default, and for the icon font).
void TextEditorApp::ensure_font_list() {
    if (fonts_listed_) return;
    fonts_listed_ = true;
    const int count = Fl::set_fonts("*");
    for (int i = 0; i < count; ++i) {
        int attr = 0;
        const char* name = Fl::get_font_name(static_cast<Fl_Font>(i), &attr);
        if (!name) continue;
        FontFace face;
        face.name = name;
        face.attr = attr;
        face.index = static_cast<Fl_Font>(i);
        font_faces_.push_back(face);
    }
}

// Installed family names (each once, in FLTK's order).
std::vector<std::string> TextEditorApp::installed_families() {
    ensure_font_list();
    std::vector<std::string> v;
    for (size_t i = 0; i < font_faces_.size(); ++i)
        if (v.empty() || v.back() != font_faces_[i].name) v.push_back(font_faces_[i].name);
    return v;
}

// The regular / bold / italic / bold-italic faces of the family `family` (compared without case,
// spaces or punctuation; a missing style falls back to the nearest one). false if not installed.
bool TextEditorApp::resolve_faces(const std::string& family, Fl_Font out[4]) {
    ensure_font_list();
    const std::string want = FontPick::normalize(FontPick::primary_family(family));
    if (want.empty()) return false;
    int face[4] = {-1, -1, -1, -1};   // index by attribute bits: bold = 1, italic = 2
    for (size_t i = 0; i < font_faces_.size(); ++i) {
        const FontFace& f = font_faces_[i];
        if (f.attr >= 0 && f.attr < 4 && face[f.attr] < 0 && FontPick::normalize(FontPick::primary_family(f.name)) == want)
            face[f.attr] = f.index;
    }
    if (face[0] < 0) return false;
    out[0] = static_cast<Fl_Font>(face[0]);
    out[1] = static_cast<Fl_Font>(face[1] >= 0 ? face[1] : face[0]);
    out[2] = static_cast<Fl_Font>(face[2] >= 0 ? face[2] : face[0]);
    out[3] = static_cast<Fl_Font>(face[3] >= 0 ? face[3] : (face[1] >= 0 ? face[1] : face[0]));
    return true;
}

// Picks the editor font. "auto" takes the first installed of FontPick::default_mono() (empty on
// Linux, where FLTK's Courier already is the system's monospace font). Unknown names keep the
// default and stay in the session file. Returns false if an explicitly named family was not found.
bool TextEditorApp::resolve_font(const std::string& name) {
    font_regular_ = FL_COURIER;
    font_bold_ = FL_COURIER_BOLD;
    font_italic_ = FL_COURIER_ITALIC;
    font_bold_italic_ = FL_COURIER_BOLD_ITALIC;
    font_family_ = "default";

    std::string family = name;
    const bool automatic = FontPick::is_auto(name);
    if (automatic) {
        const std::vector<std::string>& prefs = FontPick::default_mono();
        if (prefs.empty()) return true;
        if (FontPick::pick_first(installed_families(), prefs, &family) < 0) return true;
    }
    Fl_Font f[4];
    if (!resolve_faces(family, f)) return automatic;
    font_regular_ = f[0];
    font_bold_ = f[1];
    font_italic_ = f[2];
    font_bold_italic_ = f[3];
    font_family_ = FontPick::primary_family(family);
    return true;
}

// The interface (tabs, status bar, find bar, palette, dialogs) is drawn with FLTK's Helvetica slots.
// On Windows and macOS those are Arial / Helvetica, so they are pointed at the system UI font
// (Segoe UI, Helvetica Neue) when present. ui_font=NAME picks another family on any platform;
// ui_font=system keeps FLTK's own. Must run before the first widget is created.
bool TextEditorApp::apply_ui_font() {
    std::string family = ui_font_name_;
    const std::string n = FontPick::normalize(family);
    if (n == "system") return true;
    const bool automatic = n.empty() || n == "auto";
    if (automatic) {
        const std::vector<std::string>& prefs = FontPick::default_ui();
        if (prefs.empty()) return true;
        if (FontPick::pick_first(installed_families(), prefs, &family) < 0) return true;
    }
    Fl_Font f[4];
    if (!resolve_faces(family, f)) return automatic;
    Fl::set_font(FL_HELVETICA, f[0]);
    Fl::set_font(FL_HELVETICA_BOLD, f[1]);
    Fl::set_font(FL_HELVETICA_ITALIC, f[2]);
    Fl::set_font(FL_HELVETICA_BOLD_ITALIC, f[3]);
    return true;
}

// Finds the installed monospace families: a family is monospace if i, M, W and . are equally wide.
// Measuring loads every font once (about half a second with 500 fonts), so it only runs when the
// user asks to choose a font, and the result is kept.
void TextEditorApp::scan_monospace_fonts() {
    if (mono_scanned_) return;
    mono_scanned_ = true;
    ensure_font_list();
    std::vector<std::string> found;
    for (size_t i = 0; i < font_faces_.size(); ++i) {
        const FontFace& f = font_faces_[i];
        if (f.attr != 0 || f.index < FL_FREE_FONT) continue;           // regular faces of installed fonts only
        const std::string fam = FontPick::primary_family(f.name);
        if (fam.empty() || FontPick::find_family(found, fam) >= 0) continue;
        if (fam.find("Emoji") != std::string::npos || fam.find("emoji") != std::string::npos) continue;
        fl_font(f.index, 14);
        std::vector<int> w;
        w.push_back(static_cast<int>(fl_width("i")));
        w.push_back(static_cast<int>(fl_width("M")));
        w.push_back(static_cast<int>(fl_width("W")));
        w.push_back(static_cast<int>(fl_width(".")));
        if (FontPick::is_monospace(w)) found.push_back(fam);
    }
    std::sort(found.begin(), found.end(), [](const std::string& a, const std::string& b) {
        return FontPick::normalize(a) < FontPick::normalize(b);
    });
    mono_families_ = found;
}

void TextEditorApp::choose_editor_font() {
    if (!mono_scanned_) {
        set_status_message("Looking for monospace fonts...");
        Fl::flush();
        scan_monospace_fonts();
        set_status_message("");
    }
    if (mono_families_.empty()) { set_status_message("No monospace fonts found"); return; }
    palette_->open(">Editor Font: ", w(), h());     // the families are listed as commands
}

void TextEditorApp::set_editor_font(const std::string& name) {
    font_name_ = FontPick::is_auto(name) ? std::string(DEFAULT_FONT_NAME) : name;
    const bool found = resolve_font(font_name_);
    apply_font_changes();
    set_status_message(found ? "Editor font: " + font_family_ : "Font \"" + font_name_ + "\" not found");
}

// FLTK 1.3 draws each style run with one font and has no per-glyph fallback, so
// private-use characters (FontAwesome & co.) would show as empty boxes in a
// monospace font. Their style twins use an icon font instead; look for one among
// the installed fonts. Done lazily, the first time a document contains such glyphs.
void TextEditorApp::resolve_icon_font() {
    icon_font_resolved_ = true;
    ensure_font_list();
    int best = -1, best_score = 0, best_attr = 0;
    std::string best_name;
    for (size_t i = 0; i < font_faces_.size(); ++i) {
        const int sc = IconFont::score(font_faces_[i].name, font_faces_[i].attr, icon_font_name_);
        if (sc > best_score) { best_score = sc; best = font_faces_[i].index; best_attr = font_faces_[i].attr; best_name = font_faces_[i].name; }
    }
    if (best < 0) {
        set_status_message("No icon font found: install FontAwesome or a Nerd Font, or set icon_font=NAME in ~/.flitpad_session");
        return;
    }
    icon_font_ = static_cast<Fl_Font>(best);
    rebuild_style_table();
    for (size_t i = 0; i < open_tabs_.size(); ++i) open_tabs_[i]->editor->redraw();
    set_status_message("Icon font: " + best_name + ((best_attr & 1) ? " (bold)" : ""));
}

void TextEditorApp::apply_font_changes() {
    rebuild_style_table();
    if (run_pane_) run_pane_->set_font(font_regular_, std::max(8, font_size_ - 1));
    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        TabData* tab = open_tabs_[i];
        tab->editor->textfont(font_regular_);
        tab->editor->textsize(font_size_);
        tab->editor->linenumber_width(static_cast<int>(font_size_ * 3.3));
        tab->editor->linenumber_size(std::max(8, font_size_ - 3));
        tab->editor->highlight_data(tab->style_buffer, style_table_, STYLE_COUNT, 'A', 0, 0);
        tab->editor->redraw();
    }
}

void TextEditorApp::set_font_size(int size) {
    font_size_ = std::max(MIN_FONT_SIZE, std::min(MAX_FONT_SIZE, size));
    apply_font_changes();
    set_status_message("Font size " + std::to_string(font_size_));
}

// ---------------------------------------------------------------------------
// outside changes and dropped files
// ---------------------------------------------------------------------------

void TextEditorApp::external_change_cb(void* data) {
    TextEditorApp* self = static_cast<TextEditorApp*>(data);
    self->check_external_change(self->get_current_tab());
    if (NativeTheme::preference_changed()) NativeTheme::apply(self);   // Windows: dark / light title bar
    Fl::repeat_timeout(1.0, external_change_cb, data);
}

// If another program changed the file under this tab: reload it silently when there
// is nothing unsaved here, otherwise ask. Asked once per change.
void TextEditorApp::check_external_change(TabData* tab) {
    if (!tab || tab->is_untitled || checking_changes_) return;
    const long long modified = TextFile::modified_time(tab->filepath);
    if (modified == 0 || modified == tab->mtime) return;   // unchanged, or deleted (the text stays in the editor)

    checking_changes_ = true;
    tab->mtime = modified;
    bool reload = true;
    if (tab->is_modified) {
        reload = Dialogs::choice(this, "File changed on disk", tab->filename + " was changed on disk, and you have unsaved changes here.",
                                 {"Keep Mine", "Reload"}, 0, 0, 1) == 1;
        if (std::find(open_tabs_.begin(), open_tabs_.end(), tab) == open_tabs_.end()) reload = false;   // closed meanwhile
    }
    if (reload) reload_tab(tab);
    checking_changes_ = false;
}

void TextEditorApp::reload_tab(TabData* tab, const std::string& force_encoding) {
    std::string content, error, encoding = force_encoding.empty() ? tab->encoding : force_encoding;
    bool crlf = false;
    if (!TextFile::read(tab->filepath, content, crlf, encoding, error)) {
        set_status_message("Could not reload " + tab->filename);
        return;
    }
    const int pos = tab->editor->insert_position();
    tab->crlf = crlf;
    tab->encoding = encoding;
    tab->buffer->text(content.c_str());
    tab->undo.clear();   // the old steps no longer fit the new text
    tab->editor->insert_position(std::min(pos, tab->buffer->length()));
    tab->editor->show_insert_position();
    tab->is_modified = false;   // the text change above marked it modified
    update_tab_label(tab);
    set_status_message(force_encoding.empty() ? tab->filename + " changed on disk and was reloaded"
                                              : tab->filename + " reopened as " + encoding);
}

// Palette: what the file is saved as (marks it changed so the next save writes it that way).
void TextEditorApp::set_save_encoding(const std::string& encoding) {
    TabData* tab = get_current_tab();
    if (!tab || tab->encoding == encoding) return;
    tab->encoding = encoding;
    tab->is_modified = true;
    update_tab_label(tab);
    update_status_bar();
    set_status_message("Will be saved as " + encoding);
}

// Palette: read the file again as `encoding` (for a file that was detected wrongly).
void TextEditorApp::reopen_with_encoding(const std::string& encoding) {
    TabData* tab = get_current_tab();
    if (!tab || tab->is_untitled) return;
    if (tab->is_modified) { set_status_message("Save or close your changes first, then reopen with another encoding"); return; }
    reload_tab(tab, encoding);
    update_status_bar();
}

// ---------------------------------------------------------------------------
// crash recovery
// ---------------------------------------------------------------------------

void TextEditorApp::recovery_clear(TabData* tab) {
    if (!tab->has_snapshot) return;
    Recovery::remove_one(recovery_dir_, tab->snapshot_path);
    tab->has_snapshot = false;
}

// Copies every tab with unsaved changes into the recovery folder. Only tabs that
// changed since the last copy are written, so an idle editor does no work.
void TextEditorApp::recovery_snapshot_all() {
    static const int MAX_SNAPSHOT_BYTES = 32 * 1024 * 1024;   // bigger buffers would stall the UI every few seconds
    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        TabData* tab = open_tabs_[i];
        const int len = tab->buffer->length();
        const bool worth_keeping = tab->is_modified && !(tab->is_untitled && len == 0);
        if (!worth_keeping) { recovery_clear(tab); tab->recovery_dirty = false; continue; }
        if (!tab->recovery_dirty && tab->has_snapshot && tab->snapshot_path == tab->filepath) continue;
        if (len > MAX_SNAPSHOT_BYTES) continue;

        Recovery::Snapshot snap;
        snap.path = tab->filepath;
        snap.untitled = tab->is_untitled;
        snap.crlf = tab->crlf;
        snap.mtime = tab->mtime;
        snap.cursor = tab->editor->insert_position();
        snap.order = static_cast<int>(i);
        snap.text = buffer_range(tab->buffer, 0, len);
        if (!Recovery::write(recovery_dir_, snap)) continue;   // try again next time
        if (tab->has_snapshot && tab->snapshot_path != tab->filepath) Recovery::remove_one(recovery_dir_, tab->snapshot_path);
        tab->has_snapshot = true;
        tab->snapshot_path = tab->filepath;
        tab->recovery_dirty = false;
    }
}

void TextEditorApp::recovery_cb(void* data) {
    TextEditorApp* self = static_cast<TextEditorApp*>(data);
    self->recovery_snapshot_all();
    Fl::repeat_timeout(self->recovery_interval_, recovery_cb, data);
}

// On start: bring back what a crash (or kill, or power loss) left in the recovery folder.
void TextEditorApp::recover_unsaved() {
    const std::vector<Recovery::Snapshot> snaps = Recovery::load_all(recovery_dir_);
    if (snaps.empty()) return;

    int restored = 0, changed_on_disk = 0;
    TabData* first = nullptr;
    for (size_t i = 0; i < snaps.size(); ++i) {
        const Recovery::Snapshot& s = snaps[i];
        std::string path = s.path;
        TabData* tab = nullptr;
        for (size_t k = 0; k < open_tabs_.size(); ++k)
            if (open_tabs_[k]->filepath == path) tab = open_tabs_[k];

        if (s.untitled) {
            // Same place and name as before, unless something took that name meanwhile.
            const size_t slash = path.find_last_of("/\\");
            const std::string dir = (slash == std::string::npos) ? current_dir_ : path.substr(0, slash == 0 ? 1 : slash);
            const std::string wanted = (slash == std::string::npos) ? path : path.substr(slash + 1);
            const std::string name = PathUtil::unique_name(wanted, [&](const std::string& n) {
                return path_in_use(join_path(dir, n), nullptr);
            });
            tab = create_tab(canonical_path(join_path(dir, name)), name, s.text, true, s.crlf);
        } else if (tab) {
            tab->buffer->text(s.text.c_str());   // the session already reopened the file: put the unsaved text over it
            tab->undo.clear();
            tab->crlf = s.crlf;
        } else {
            const size_t slash = path.find_last_of("/\\");
            const std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
            tab = create_tab(path, name, s.text, false, s.crlf);
        }
        if (!tab) continue;

        tab->is_modified = true;
        tab->recovery_dirty = true;   // written again by the next timer tick under this session
        if (!tab->is_untitled) {
            // If the file changed on disk since the snapshot, keep the old time: the usual
            // "changed on disk, and you have unsaved changes" question then appears.
            const long long now = TextFile::modified_time(tab->filepath);
            tab->mtime = (s.mtime != 0) ? s.mtime : now;
            if (s.mtime != 0 && now != 0 && now != s.mtime) ++changed_on_disk;
        }
        tab->editor->insert_position(std::min(s.cursor, tab->buffer->length()));
        tab->editor->show_insert_position();
        update_tab_label(tab);
        if (!first) first = tab;
        ++restored;
    }
    if (!restored) return;
    if (first) {
        tabs_->value(first->group);
        first->editor->take_focus();
    }
    std::string msg = "Recovered " + std::to_string(restored) + " unsaved file" + (restored == 1 ? "" : "s") +
                      " from the last session";
    if (changed_on_disk) msg += " (" + std::to_string(changed_on_disk) + " changed on disk meanwhile)";
    update_status_bar();
    set_status_message(msg);
}

// ---------------------------------------------------------------------------
// run command + output panel
// ---------------------------------------------------------------------------

#ifdef _WIN32
static const bool ON_WINDOWS = true;
#else
static const bool ON_WINDOWS = false;
#endif

static double now_seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static std::string folder_of(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    if (slash == std::string::npos) return ".";
    return slash == 0 ? path.substr(0, 1) : path.substr(0, slash);
}

// One command is remembered per file type (py, cpp, ...), so F5 runs "the same thing" next time.
std::string TextEditorApp::run_key(const TabData* tab) const {
    const std::string ext = tab ? RunLogic::extension_key(tab->filename) : std::string();
    return "run_" + (ext.empty() ? std::string("other") : ext);
}

std::string TextEditorApp::build_key(const TabData* tab) const {
    const std::string ext = tab ? RunLogic::extension_key(tab->filename) : std::string();
    return "build_" + (ext.empty() ? std::string("other") : ext);
}

// The folder `up` levels above `dir`.
static std::string folder_above(std::string dir, int up) {
    while (up-- > 0 && dir.size() > 1) dir = folder_of(dir);
    return dir;
}

// What F9 runs for this file and where: the user's command for the file type, else the default.
// A user command runs in the file's folder.
static RunLogic::BuildPlan effective_build(const std::string& user_cmd, const std::string& file_name, const std::string& file_folder) {
    RunLogic::BuildPlan p;
    if (!user_cmd.empty()) { p.command = user_cmd; return p; }
    const std::function<bool(int, const std::string&)> exists = [&file_folder](int up, const std::string& name) {
        std::ifstream f(join_path(folder_above(file_folder, up), name).c_str());
        return f.good();
    };
    return RunLogic::default_build(file_name, exists, ON_WINDOWS);
}

void TextEditorApp::build_current() {
    TabData* tab = get_current_tab();
    if (!tab) { set_status_message("Open a file to build it"); return; }
    if (tab->is_untitled && tab->filepath.empty()) { set_status_message("Save the file first, then build it"); return; }
    const std::string folder = folder_of(tab->filepath);
    RunLogic::BuildPlan plan = effective_build(session_.settings.get(build_key(tab)), tab->filename, folder);
    if (plan.command.empty()) {   // nothing known for this kind of file: ask once
        set_build_command(true);
        return;
    }
    run_command(plan.command, true, folder_above(folder, plan.up));
}

// Asks for the Build or Run command of the current file type; an empty answer goes back to the default.
void TextEditorApp::set_build_command(bool then_build) {
    TabData* tab = get_current_tab();
    if (!tab) return;
    const std::string folder = folder_of(tab->filepath);
    const std::string ext = RunLogic::extension_key(tab->filename);
    const std::string kind = ext.empty() ? std::string("this kind of file") : "." + ext + " files";
    const RunLogic::BuildPlan cur = effective_build(session_.settings.get(build_key(tab)), tab->filename, folder);
    std::string answer;
    if (!Dialogs::input(this, "Build command", "Build command for " + kind + "  (%f file, %n name, %e name without extension, %d folder; empty = default)",
                        cur.command, answer, then_build ? "Build" : "Save"))
        return;
    while (!answer.empty() && (answer[0] == ' ' || answer[0] == '\t')) answer.erase(0, 1);
    while (!answer.empty() && (answer[answer.size() - 1] == ' ' || answer[answer.size() - 1] == '\t')) answer.erase(answer.size() - 1);
    session_.settings.set(build_key(tab), answer);
    set_status_message(answer.empty() ? "Build command for " + kind + ": default" : "Build command for " + kind + " saved");
    if (then_build) build_current();
}

void TextEditorApp::set_run_command() {
    TabData* tab = get_current_tab();
    if (!tab) return;
    const std::string ext = RunLogic::extension_key(tab->filename);
    const std::string kind = ext.empty() ? std::string("this kind of file") : "." + ext + " files";
    std::string cur = session_.settings.get(run_key(tab));
    if (cur.empty()) cur = RunLogic::default_command(tab->filename, ON_WINDOWS);
    std::string answer;
    if (!Dialogs::input(this, "Run command", "Run command for " + kind + "  (%f file, %n name, %e name without extension, %d folder; empty = default)", cur, answer, "Save"))
        return;
    while (!answer.empty() && (answer[0] == ' ' || answer[0] == '\t')) answer.erase(0, 1);
    while (!answer.empty() && (answer[answer.size() - 1] == ' ' || answer[answer.size() - 1] == '\t')) answer.erase(answer.size() - 1);
    session_.settings.set(run_key(tab), answer);
    run_field_tab_ = nullptr;
    load_run_field();
    set_status_message(answer.empty() ? "Run command for " + kind + ": default" : "Run command for " + kind + " saved");
}

void TextEditorApp::load_run_field() {
    if (!run_pane_ || runner_.running() || run_pane_->command_has_focus()) return;
    TabData* tab = get_current_tab();
    run_field_tab_ = tab;
    if (!tab) return;
    std::string cmd = session_.settings.get(run_key(tab));
    if (cmd.empty()) cmd = RunLogic::default_command(tab->filename, ON_WINDOWS);
    run_pane_->set_command(cmd);
}

void TextEditorApp::show_run_pane(bool show) {
    if (show == run_visible_) return;
    run_visible_ = show;
    layout();
    if (show) load_run_field();
    else if (TabData* tab = get_current_tab()) tab->editor->take_focus();
}

void TextEditorApp::run_current() {
    TabData* tab = get_current_tab();
    if (!tab) { set_status_message("Open a file to run it"); return; }
    std::string cmd = session_.settings.get(run_key(tab));
    if (cmd.empty()) cmd = RunLogic::default_command(tab->filename, ON_WINDOWS);
    if (cmd.empty()) {   // nothing known for this kind of file: let the user type one
        show_run_pane(true);
        load_run_field();
        run_pane_->set_status("Type a command and press Enter. %f = this file, %d = its folder, %e = its name without extension");
        run_pane_->focus_command();
        return;
    }
    run_command(cmd);
}

void TextEditorApp::run_command(const std::string& raw, bool is_build, const std::string& folder) {
    std::string command = raw;
    while (!command.empty() && (command[0] == ' ' || command[0] == '\t')) command.erase(0, 1);
    while (!command.empty() && (command[command.size() - 1] == ' ' || command[command.size() - 1] == '\t')) command.erase(command.size() - 1);
    if (command.empty()) return;
    TabData* tab = get_current_tab();

    // The command works on files on disk: save what is open (not the untitled ones, except this file if it is used).
    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        TabData* t = open_tabs_[i];
        if (!t->is_modified) continue;
        if (t->is_untitled && !(t == tab && RunLogic::uses_file(command))) continue;
        if (!save_tab(t)) return;
    }

    const std::string file = tab ? tab->filepath : std::string();
    const std::string expanded = RunLogic::expand(command, file, ON_WINDOWS);
    run_folder_ = !folder.empty() ? folder : tab ? folder_of(tab->filepath) : current_dir_;
    if (tab && !is_build) session_.settings.set(run_key(tab), command);

    stop_run();
    show_run_pane(true);
    if (!is_build) {                      // the panel's field belongs to the Run command
        run_field_tab_ = tab;
        run_pane_->set_command(command);
    }
    run_pane_->clear();
    run_filter_ = RunLogic::OutputFilter();
    run_pane_->append_note("$ " + expanded + "\n");

    std::string error;
    if (!runner_.start(expanded, run_folder_, error)) {
        run_pane_->append_note(error + "\n");
        run_pane_->set_status("Could not start");
        return;
    }
    run_started_ = now_seconds();
    run_pane_->set_running(true);
    run_pane_->set_status(is_build ? "Building..." : "Running...");
    if (tabs_) tabs_->redraw_bar();
    Fl::add_timeout(0.03, run_poll_cb, this);
}

void TextEditorApp::run_poll_cb(void* data) { static_cast<TextEditorApp*>(data)->run_poll(); }

void TextEditorApp::run_poll() {
    std::string out;
    const bool more = runner_.poll(out);
    if (!out.empty()) run_pane_->append(run_filter_.feed(out));
    if (more) { Fl::repeat_timeout(0.03, run_poll_cb, this); return; }

    char line[96];
    const double secs = now_seconds() - run_started_;
    std::snprintf(line, sizeof(line), "exit code %d, %.1f s", runner_.exit_code(), secs);
    run_pane_->append_note(std::string("\n[") + line + "]\n");
    run_pane_->set_status(line);
    run_pane_->set_running(false);
    if (tabs_) tabs_->redraw_bar();
}

void TextEditorApp::stop_run() {
    if (!runner_.running()) return;
    Fl::remove_timeout(run_poll_cb, this);
    runner_.stop();
    run_pane_->append(run_filter_.feed(""));
    run_pane_->append_note("\n[stopped]\n");
    run_pane_->set_status("Stopped");
    run_pane_->set_running(false);
    if (tabs_) tabs_->redraw_bar();
}

// Double-click on a line of output such as "src/a.cpp:12:5: error: ...": open that place.
void TextEditorApp::open_output_location(const std::string& line) {
    std::string path;
    int ln = 0, col = 0;
    if (!RunLogic::parse_location(line, path, ln, col)) return;
    const bool absolute = !path.empty() && (path[0] == '/' || path[0] == '\\' || (path.size() > 2 && path[1] == ':'));
    if (!absolute) path = join_path(run_folder_.empty() ? current_dir_ : run_folder_, path);
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { set_status_message("Not found: " + path); return; }
    std::fclose(f);
    open_file(path);
    goto_line_col(ln, col);
}

// Files dropped on the editor or the sidebar (or "copy file" + paste): open them;
// a dropped folder becomes the sidebar folder. False if the text is not a file list.
bool TextEditorApp::open_dropped(const std::string& text) {
    const std::vector<std::string> paths = PathUtil::parse_dropped_paths(
        text, [](const std::string& p) { return TextFile::modified_time(p) != 0; });
    if (paths.empty()) return false;
    for (size_t i = 0; i < paths.size(); ++i) {
        if (fl_filename_isdir(paths[i].c_str())) set_current_dir(get_absolute_path(paths[i]));
        else open_file(paths[i]);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Ctrl+Tab switcher
// ---------------------------------------------------------------------------

void TextEditorApp::activate_tab(TabData* tab) {
    tabs_->value(tab->group);
    tabs_->set_changed();
    tabs_->do_callback();   // tabs_cb focuses the editor and refreshes the status bar
}

// Ctrl+Tab opens a list of the open files in tab order, with full paths, and moves down
// to the next one; every further Tab moves down, Shift+Tab (or Ctrl+Shift+Tab to begin
// with) moves up, and releasing Ctrl switches to the selected file.
void TextEditorApp::show_tab_switcher(bool backwards) {
    if (!switcher_ || open_tabs_.size() < 2) return;

    switcher_tabs_ = open_tabs_;
    int current = 0;
    std::vector<TabSwitcher::Entry> entries;
    for (size_t i = 0; i < switcher_tabs_.size(); ++i) {
        const TabData* t = switcher_tabs_[i];
        if (t == get_current_tab()) current = static_cast<int>(i);
        TabSwitcher::Entry e;
        e.title = t->filename + (t->is_modified ? " *" : "");
        e.path = t->is_untitled ? t->filepath + "   (not saved yet)" : t->filepath;
        entries.push_back(e);
    }
    switcher_->open(entries, current, w(), h());   // starts on the current file ...
    switcher_->move(backwards ? -1 : 1);           // ... and the key press moves from there (wraps around)
}

void TextEditorApp::commit_tab_switcher() {
    if (!switcher_ || !switcher_->visible()) return;
    const int row = switcher_->selected();
    switcher_->close();
    if (row >= 0 && row < static_cast<int>(switcher_tabs_.size()) &&
        std::find(open_tabs_.begin(), open_tabs_.end(), switcher_tabs_[static_cast<size_t>(row)]) != open_tabs_.end())
        activate_tab(switcher_tabs_[static_cast<size_t>(row)]);
    switcher_tabs_.clear();
}

// ---------------------------------------------------------------------------
// editor key bindings
// ---------------------------------------------------------------------------

int TextEditorApp::kf_smart_enter(int, Fl_Text_Editor* e) {
    Fl_Text_Buffer* buf = e->buffer();
    int s = 0, en = 0;
    if (buf->selection_position(&s, &en)) {
        buf->remove_selection();
        e->insert_position(s);
    }
    int pos = e->insert_position();
    std::string before = buffer_range(buf, buf->line_start(pos), pos);
    std::string after = buffer_range(buf, pos, buf->line_end(pos));

    TextEditorApp* app = static_cast<TextEditorApp*>(e->top_window());
    TabData* tab = app ? app->tab_for_editor(e) : nullptr;
    EditHelpers::NewlineEdit ed = EditHelpers::smart_newline(tab ? tab->language : "Plain Text", before, after, TAB_WIDTH);

    if (ed.delete_before > 0) {
        buf->remove(pos - ed.delete_before, pos);
        pos -= ed.delete_before;
    }
    if (!ed.text.empty()) {
        buf->insert(pos, ed.text.c_str());
        pos += static_cast<int>(ed.text.size());
    }
    e->insert_position(pos - ed.cursor_back);
    e->show_insert_position();
    return 1;
}

int TextEditorApp::kf_tab(int, Fl_Text_Editor* e) {
    Fl_Text_Buffer* buf = e->buffer();
    TextEditorApp* app = static_cast<TextEditorApp*>(e->top_window());
    TabData* tab = app ? app->tab_for_editor(e) : nullptr;

    int s = 0, en = 0;
    if (tab && buf->selection_position(&s, &en) && buf->line_start(s) != buf->line_start(en > s ? en - 1 : en)) {
        int a, b;
        bool has_sel;
        selection_lines(tab, a, b, has_sel);
        std::string out = EditHelpers::indent_lines(buffer_range(buf, a, b), TAB_WIDTH);
        buf->replace(a, b, out.c_str());
        buf->select(a, a + static_cast<int>(out.size()));
        e->insert_position(a + static_cast<int>(out.size()));
        return 1;
    }
    if (buf->selection_position(&s, &en)) {
        buf->remove_selection();
        e->insert_position(s);
    }
    int pos = e->insert_position();
    int col = buf->count_displayed_characters(buf->line_start(pos), pos);
    int n = TAB_WIDTH - (col % TAB_WIDTH);
    buf->insert(pos, std::string(static_cast<size_t>(n), ' ').c_str());
    e->insert_position(pos + n);
    e->show_insert_position();
    return 1;
}

int TextEditorApp::kf_shift_tab(int, Fl_Text_Editor* e) {
    Fl_Text_Buffer* buf = e->buffer();
    TextEditorApp* app = static_cast<TextEditorApp*>(e->top_window());
    TabData* tab = app ? app->tab_for_editor(e) : nullptr;
    if (!tab) return 1;

    int a, b;
    bool has_sel;
    selection_lines(tab, a, b, has_sel);
    std::string block = buffer_range(buf, a, b);
    std::string out = EditHelpers::outdent_lines(block, TAB_WIDTH);
    if (out == block) return 1;
    int cursor = e->insert_position();
    buf->replace(a, b, out.c_str());
    if (has_sel) {
        buf->select(a, a + static_cast<int>(out.size()));
        e->insert_position(a + static_cast<int>(out.size()));
    } else {
        int delta = static_cast<int>(out.size()) - static_cast<int>(block.size());
        e->insert_position(std::max(a, cursor + delta));
    }
    e->show_insert_position();
    return 1;
}

// ---------------------------------------------------------------------------
// window-level shortcuts
// ---------------------------------------------------------------------------

int TextEditorApp::handle(int event) {
    // the file dialog is an overlay in this window: it gets every event, the editor's shortcuts none
    if (FileChooser::active() || Dialogs::active()) return Fl_Double_Window::handle(event);
    // FLTK closes a window on Escape; here that would pop up the "save before exiting?" question
    // whenever Escape is pressed in the editor. Quitting is Ctrl+Q or the window's close button.
    if (event == FL_SHORTCUT && Fl::event_key() == FL_Escape && !(palette_ && palette_->visible())) return 1;
    if (event == FL_KEYBOARD && Fl::event_key() == FL_Escape && find_bar_ && find_bar_->visible() &&
        !(palette_ && palette_->visible())) {
        find_bar_->close();
        return 1;
    }
    if (palette_ && palette_->visible()) {
        if (event == FL_PUSH && !Fl::event_inside(palette_)) { palette_->close(); return 1; }
        if (event == FL_KEYBOARD || event == FL_SHORTCUT || event == FL_KEYUP) return 1;   // the palette owns the keyboard
    }
    if (switcher_ && switcher_->visible()) {
        if (event == FL_KEYBOARD) {
            const int key = Fl::event_key();
            if (key == FL_Tab) switcher_->move((Fl::event_state() & FL_SHIFT) ? -1 : 1);
            else if (key == FL_Down) switcher_->move(1);
            else if (key == FL_Up) switcher_->move(-1);
            else if (key == FL_Escape) { switcher_->close(); switcher_tabs_.clear(); }
            else if (key == FL_Enter || key == FL_KP_Enter) commit_tab_switcher();
            return 1;   // nothing reaches the editor while the list is open
        }
        if (event == FL_KEYUP) {
            const int key = Fl::event_key();
            if (key == FL_Control_L || key == FL_Control_R) commit_tab_switcher();   // releasing Ctrl = switch
            return 1;
        }
        if (event == FL_PUSH) {
            const int row = switcher_->row_at(Fl::event_x(), Fl::event_y());
            if (row >= 0) { switcher_->select(row); commit_tab_switcher(); }
            else { switcher_->close(); switcher_tabs_.clear(); }
            return 1;
        }
        if (event == FL_UNFOCUS) { switcher_->close(); switcher_tabs_.clear(); }
    }

    if (ac_popup_ && ac_popup_->visible()) {
        if (event == FL_PUSH && !Fl::event_inside(ac_popup_)) ac_close();
        if (event == FL_UNFOCUS || event == FL_MOUSEWHEEL) { if (event == FL_UNFOCUS) ac_close(); }
    }

    if (open_tabs_.empty()) {   // no editor to drop onto: the window itself takes the files
        if (event == FL_DND_ENTER || event == FL_DND_DRAG || event == FL_DND_RELEASE || event == FL_DND_LEAVE) return 1;
        if (event == FL_PASTE && Fl::event_text() &&
            open_dropped(std::string(Fl::event_text(), static_cast<size_t>(Fl::event_length()))))
            return 1;
    }

    if (event == FL_KEYBOARD) {
        const int key = Fl::event_key();
        const int state = Fl::event_state();

        if (file_browser_ && file_browser_->value() > 0 && Fl::focus() == file_browser_) {
            if (key == (FL_F + 2)) { rename_selected_file(); return 1; }
            if (key == FL_Delete) { delete_selected_file(); return 1; }
        }

        if (key == (FL_F + 1)) { show_palette(">"); return 1; }
        if (key == (FL_F + 9) && !(state & (FL_CTRL | FL_ALT))) { build_current(); return 1; }
        if (key == (FL_F + 5)) { if (state & FL_SHIFT) stop_run(); else run_current(); return 1; }
        if ((state & FL_CTRL) && !(state & (FL_ALT | FL_SHIFT)) && (key == 'j' || key == 'J')) { show_run_pane(!run_visible_); return 1; }

        if ((state & FL_ALT) && !(state & (FL_CTRL | FL_SHIFT)) && (key == 'z' || key == 'Z')) { toggle_wrap(); return 1; }

        if (key == (FL_F + 3)) {
            find_again((state & FL_SHIFT) != 0);
            return 1;
        }

        if ((state & FL_ALT) && !(state & (FL_CTRL | FL_SHIFT)) && (key == FL_Up || key == FL_Down)) {
            run_menu_command(key == FL_Up ? CMD_LINE_UP : CMD_LINE_DOWN);
            return 1;
        }

        if (state & FL_CTRL) {
            switch (key) {
                case 's': case 'S':
                    if (state & FL_SHIFT) save_current_file_as(); else save_current_file();
                    return 1;
                case 'o': case 'O':
                    if (state & FL_SHIFT) show_palette("@"); else open_file_dialog();
                    return 1;
                case 'p': case 'P': show_palette((state & FL_SHIFT) ? ">" : ""); return 1;
                case 'b': case 'B': toggle_sidebar(); return 1;
                case ' ': complete_word(); return 1;
                case 'w': case 'W': close_current_tab(); return 1;
                case 'q': case 'Q': try_quit(); return 1;
                case 'n': case 'N': new_file(); return 1;
                case 'f': case 'F':
                    if (state & FL_SHIFT) show_palette("?"); else show_find_bar(false);
                    return 1;
                case 'h': case 'H': show_find_bar(true); return 1;
                case 'g': case 'G': goto_line(); return 1;
                case '/': toggle_comment(); return 1;
                case 'd': case 'D': run_menu_command(CMD_DUPLICATE_LINE); return 1;
                case 'k': case 'K': run_menu_command(CMD_DELETE_LINE); return 1;
                case 'l': case 'L': edit_command(EC_SELECT_LINE); return 1;
                case 'j': case 'J': edit_command(EC_JOIN); return 1;   // (Ctrl+J alone is the output panel)
                case ']': edit_command(EC_MATCH_BRACKET); return 1;
                case '=': case '+': case FL_KP + '+': set_font_size(font_size_ + 1); return 1;
                case '-': case FL_KP + '-': set_font_size(font_size_ - 1); return 1;
                case '0': case FL_KP + '0': set_font_size(DEFAULT_FONT_SIZE); return 1;
                case FL_Tab: show_tab_switcher((state & FL_SHIFT) != 0); return 1;
                default: break;
            }
        }
    }

    // Right-click in the editor: the caret moves to the click unless it
    // landed inside the selection, then the context menu opens.
    if (event == FL_PUSH && Fl::event_button() == FL_RIGHT_MOUSE) {
        TabData* tab = get_current_tab();
        if (tab && Fl::event_inside(tab->editor)) {
            tab->editor->take_focus();
            int pos = static_cast<CodeEditor*>(tab->editor)->position_at(Fl::event_x(), Fl::event_y());
            int s = 0, e = 0;
            if (!(tab->buffer->selection_position(&s, &e) && pos >= s && pos <= e)) {
                tab->buffer->unselect();
                tab->editor->insert_position(pos);
            }
            show_context_menu();
            update_status_bar();
            return 1;
        }
    }

    int ret = Fl_Double_Window::handle(event);
    // Update after the child widgets processed the event; before it the status bar
    // would always lag one keystroke behind and never follow mouse clicks.
    if (event == FL_KEYBOARD || event == FL_RELEASE || event == FL_DRAG) update_status_bar();
    return ret;
}

// ---------------------------------------------------------------------------
// window chrome: layout, sidebar
// ---------------------------------------------------------------------------

// The find bar floats over the editor, which repaints itself (a line after typing, everything
// after scrolling) without knowing the bar is there. So the bar is painted again after every
// update; the window clips it to what was damaged.
void TextEditorApp::draw() {
    Fl_Double_Window::draw();
    if (find_bar_ && find_bar_->visible() && !FileChooser::active() && !Dialogs::active()) draw_child(*find_bar_);
    if (ac_popup_ && ac_popup_->visible() && !FileChooser::active() && !Dialogs::active()) draw_child(*ac_popup_);
    // An open box, menu or file dialog stays on top: a widget under it that repaints itself (a hover in the
    // sidebar, the output panel) must not paint over it.
    if (tabs_ && !FileChooser::active() && !Dialogs::active()) static_cast<CustomTabs*>(tabs_)->draw_tip();
    if (Fl_Widget* top = FileChooser::top()) draw_child(*top);
    if (Fl_Widget* top = Dialogs::top()) draw_child(*top);
}

void TextEditorApp::resize(int X, int Y, int W, int H) {
    Fl_Double_Window::resize(X, Y, W, H);
    layout();
}

// Everything is placed explicitly (no gaps): [header + file list | splitter | tabs] over the status bar.
void TextEditorApp::layout() {
    if (!file_browser_ || !tabs_ || !status_bar_ || !sidebar_header_ || !splitter_) return;
    const int body_h = h() - STATUS_HEIGHT;
    const int sw = sidebar_visible_ ? sidebar_w_ : 0;
    if (sidebar_visible_) {
        sidebar_header_->resize(0, 0, sw, SIDEBAR_HEADER);
        // the Symbols section sits under the file list when the file has symbols
        const int avail = body_h - SIDEBAR_HEADER;
        const bool show_syms = symbols_ && symbols_on_ && symbols_->count() > 0 && avail >= 240;   // not in a tiny window
        int sym_h = 0;
        if (show_syms) sym_h = symbols_->collapsed() ? SymbolPanel::HEADER_H : std::max(SymbolPanel::HEADER_H + 60, std::min(sym_h_, avail - 120));
        file_browser_->resize(0, SIDEBAR_HEADER, sw, avail - sym_h);
        if (show_syms) {
            symbols_->place(0, body_h - sym_h, sw, sym_h);
            symbols_->show();
            if (symbols_->collapsed()) sym_splitter_->hide();
            else { sym_splitter_->resize(0, body_h - sym_h - 2, sw, 5); sym_splitter_->show(); }
        } else if (symbols_) {
            symbols_->hide();
            sym_splitter_->hide();
        }
        splitter_->resize(sw - 2, 0, 5, body_h);
        sidebar_header_->show();
        file_browser_->show();
        splitter_->show();
    } else {
        sidebar_header_->hide();
        file_browser_->hide();
        splitter_->hide();
        if (symbols_) { symbols_->hide(); sym_splitter_->hide(); }
    }
    const int run_h = run_visible_ ? std::max(80, std::min(run_h_, body_h - 150)) : 0;
    tabs_->resize(sw, 0, w() - sw, body_h - run_h);
    // Fl_Tabs scales its pages in proportion to its own size, which moves the page up when the area
    // shrinks; the pages always sit right under the tab bar and fill the rest.
    for (int i = 0; i < tabs_->children(); ++i)
        tabs_->child(i)->resize(tabs_->x(), tabs_->y() + CustomTabs::BAR_HEIGHT, tabs_->w(), tabs_->h() - CustomTabs::BAR_HEIGHT);
    tabs_->init_sizes();
    if (run_pane_ && run_splitter_) {
        if (run_visible_) {
            run_pane_->place(sw, body_h - run_h, w() - sw, run_h);
            run_splitter_->resize(sw, body_h - run_h - 2, w() - sw, 5);
            run_pane_->show();
            run_splitter_->show();
        } else {
            run_pane_->hide();
            run_splitter_->hide();
        }
    }
    if (find_bar_) find_bar_->place(sw, CustomTabs::BAR_HEIGHT, w() - sw);
    status_bar_->resize(0, body_h, w(), STATUS_HEIGHT);
    init_sizes();
    redraw();
}

void TextEditorApp::toggle_sidebar() {
    sidebar_visible_ = !sidebar_visible_;
    layout();
    if (TabData* tab = get_current_tab()) tab->editor->take_focus();
}

void TextEditorApp::set_sidebar_width(int width) {
    sidebar_w_ = std::max(140, std::min(width, std::max(140, std::min(600, w() - 300))));
    layout();
}

void TextEditorApp::update_sidebar_header() {
    if (!sidebar_header_) return;
    std::string d = current_dir_;
    while (d.size() > 1 && (d[d.size() - 1] == '/' || d[d.size() - 1] == '\\')) d.erase(d.size() - 1);
    const size_t slash = d.find_last_of("/\\");
    std::string base = (slash == std::string::npos || d.size() == 1) ? d : d.substr(slash + 1);
    const std::string shown = base;
    sidebar_header_->copy_label(shown.c_str());
    sidebar_header_->labelcolor(Theme::rgb(ColorMath::ensure_contrast(ColorMath::blend(Theme::panel_hex(), Theme::scheme().text, 0.9), Theme::panel_hex())));
    sidebar_header_->redraw();
}

void TextEditorApp::apply_editor_prefs() {
    for (size_t i = 0; i < open_tabs_.size(); ++i) {
        CodeEditor* e = static_cast<CodeEditor*>(open_tabs_[i]->editor);
        e->guides = show_guides_;
        e->line_marker = show_line_marker_;
        e->bracket_match = match_brackets_;
        e->redraw();
    }
}

void TextEditorApp::status_clicked(int segment) {
    switch (segment) {
        case StatusBar::SEG_POS: show_palette(":"); break;
        case StatusBar::SEG_EOL: toggle_eol(); break;
        case StatusBar::SEG_ENC: show_palette(">Encoding: Reopen"); break;
        case StatusBar::SEG_LANG: show_palette(">Language: "); break;
        default: break;
    }
}

void TextEditorApp::toggle_wrap() {
    TabData* tab = get_current_tab();
    if (!tab) return;
    tab->wrap_override = tab->wrapped ? 2 : 1;
    configure_editor(tab);
    tab->editor->redraw();
    set_status_message(tab->wrapped ? "Word wrap on" : "Word wrap off");
}

void TextEditorApp::toggle_eol() {
    TabData* tab = get_current_tab();
    if (!tab) return;
    tab->crlf = !tab->crlf;
    if (!tab->is_modified) { tab->is_modified = true; update_tab_label(tab); }
    update_status_bar();
    set_status_message(std::string("Line endings will be saved as ") + (tab->crlf ? "CRLF" : "LF"));
}

void TextEditorApp::set_language(TabData* tab, const std::string& language) {
    if (!tab) return;
    tab->language = language;
    configure_editor(tab);
    restyle_tab(tab);
    tab->editor->redraw();
    update_status_bar();
    set_status_message("Language: " + language);
}

// ---------------------------------------------------------------------------
// command palette, quick open, go to symbol, search in files
// ---------------------------------------------------------------------------

static const char* const LANGUAGE_NAMES[] = {
    "Plain Text", "Batch", "C", "C++", "C#", "CMake", "CSS", "Dart", "Diff", "Dockerfile", "Go", "Groovy", "Haskell", "HTML", "INI",
    "JSON", "Java", "JavaScript", "Julia", "Kotlin", "Lua", "Makefile", "Markdown", "Nim", "Objective-C", "PHP", "Perl",
    "PowerShell", "Python", "R", "Ruby", "Rust", "SQL", "Scala", "Shell Script", "Swift", "TOML", "TypeScript", "Vala",
    "YAML", "Zig", nullptr};

static bool is_absolute_path_string(const std::string& p) {
    return !p.empty() && (p[0] == '/' || p[0] == '\\' || (p.size() > 2 && p[1] == ':'));
}

std::string TextEditorApp::resolve_palette_path(const std::string& p) const {
    if (is_absolute_path_string(p)) return p;
    return join_path(file_cache_root_.empty() ? current_dir_ : file_cache_root_, p);
}

std::string TextEditorApp::palette_display_path(const std::string& absolute) const {
    const std::string root = ends_with_slash(file_cache_root_) ? file_cache_root_ : file_cache_root_ + "/";
    if (!file_cache_root_.empty() && absolute.compare(0, root.size(), root) == 0) return absolute.substr(root.size());
    return absolute;
}

void TextEditorApp::refresh_file_cache(bool force) {
    const long now = static_cast<long>(std::time(nullptr));
    if (!force && file_cache_root_ == current_dir_ && now - file_cache_time_ < 8) return;
    file_cache_root_ = current_dir_;
    file_cache_ = ProjectIndex::list_files(current_dir_);
    file_cache_time_ = now;
}

void TextEditorApp::show_palette(const std::string& text) {
    if (!palette_) return;
    refresh_file_cache(false);
    std::string d = current_dir_;
    while (d.size() > 1 && (d[d.size() - 1] == '/' || d[d.size() - 1] == '\\')) d.erase(d.size() - 1);
    const size_t slash = d.find_last_of("/\\");
    palette_->hooks.root_label = (slash == std::string::npos || d.size() == 1) ? d : d.substr(slash + 1);
    if (switcher_) switcher_->close();
    palette_->open(text, w(), h());
}

void TextEditorApp::goto_line_col(int line, int col) {
    TabData* tab = get_current_tab();
    if (!tab || line < 1) return;
    Fl_Text_Buffer* buf = tab->buffer;
    int pos = buf->skip_lines(0, line - 1);
    if (col > 1) pos = std::min(pos + col - 1, buf->line_end(pos));
    tab->buffer->unselect();
    static_cast<CodeEditor*>(tab->editor)->scroll(std::max(1, line - 8), 0);   // roughly centre it
    tab->editor->insert_position(pos);
    tab->editor->show_insert_position();
    tab->editor->take_focus();
    update_status_bar();
}

void TextEditorApp::open_file_at(const std::string& path, int line) {
    open_file(resolve_palette_path(path));
    goto_line_col(line, 0);
}

void TextEditorApp::setup_palette() {
    Palette::Hooks& hk = palette_->hooks;

    hk.files = [this]() -> const std::vector<std::string>& { return file_cache_; };
    hk.open_files = [this]() {
        std::vector<std::string> out;
        TabData* cur = get_current_tab();
        if (cur && !cur->is_untitled) out.push_back(palette_display_path(cur->filepath));
        for (size_t i = 0; i < open_tabs_.size(); ++i)
            if (open_tabs_[i] != cur && !open_tabs_[i]->is_untitled) out.push_back(palette_display_path(open_tabs_[i]->filepath));
        return out;
    };
    hk.open_file = [this](const std::string& p) { open_file(resolve_palette_path(p)); };
    hk.symbols = [this]() {
        TabData* tab = get_current_tab();
        if (!tab) return std::vector<Fuzzy::Symbol>();
        char* text = tab->buffer->text();
        const std::string content = text ? text : "";
        std::free(text);
        return Fuzzy::find_symbols(tab->language, content);
    };
    hk.line_count = [this]() {
        TabData* tab = get_current_tab();
        return tab ? tab->buffer->count_lines(0, tab->buffer->length()) + 1 : 0;
    };
    hk.goto_line = [this](int line, int col) { goto_line_col(line, col); };
    hk.open_at = [this](const std::string& path, int line) { open_file_at(path, line); };
    hk.search = [this](const std::string& q) {
        refresh_file_cache(true);
        set_status_message("Searching for \"" + q + "\"...");
        Fl::flush();
        const ProjectIndex::SearchResult r = ProjectIndex::search(file_cache_root_, file_cache_, q, false);
        set_status_message("");
        return r;
    };
    hk.closed = [this]() {
        if (TabData* tab = get_current_tab()) tab->editor->take_focus();
        update_status_bar();
    };

    hk.commands = [this]() {
        std::vector<Palette::Command> v;
        TextEditorApp* app = this;
#define ADD(LABEL, KEYS, ...) do { Palette::Command c; c.name = LABEL; c.shortcut = KEYS; c.run = [app]() { __VA_ARGS__; }; v.push_back(c); } while (0)
        ADD("New File", "Ctrl+N", app->new_file());
        ADD("Open File...", "Ctrl+O", app->open_file_dialog());
        ADD("Save", "Ctrl+S", app->save_current_file());
        ADD("Save As...", "Ctrl+Shift+S", app->save_current_file_as());
        ADD("Close Tab", "Ctrl+W", app->close_current_tab());
        ADD("Close Other Tabs", "", if (TabData* t = app->get_current_tab()) app->run_tab_command(t, TAB_CLOSE_OTHERS));
        ADD("Close All Tabs", "", if (TabData* t = app->get_current_tab()) app->run_tab_command(t, TAB_CLOSE_ALL));
        ADD("Copy File Path", "", if (TabData* t = app->get_current_tab()) { copy_to_clipboard(t->filepath); app->set_status_message("Copied " + t->filepath); });
        ADD("Reload File from Disk", "", {
            TabData* t = app->get_current_tab();
            if (t && !t->is_untitled && (!t->is_modified || Dialogs::choice(app, "Reload file", "Discard your unsaved changes and reload " + t->filename + "?", {"Cancel", "Reload"}, 0, 0, 1) == 1))
                app->reload_tab(t);
        });
        ADD("Go to File...", "Ctrl+P", app->show_palette(""));
        ADD("Go to Line...", "Ctrl+G", app->show_palette(":"));
        ADD("Go to Symbol in File...", "Ctrl+Shift+O", app->show_palette("@"));
        ADD("Toggle Symbols Panel", "", app->toggle_symbols());
        ADD("Search in Files...", "Ctrl+Shift+F", app->show_palette("?"));
        ADD("Find...", "Ctrl+F", app->show_find_bar(false));
        ADD("Replace...", "Ctrl+H", app->show_find_bar(true));
        ADD("Replace in All Open Files...", "", { app->show_find_bar(true); app->set_status_message("Type the text and its replacement, then press the \"All files\" button (Ctrl+Shift+Enter)"); });
        ADD("Find: Toggle Match Case", "Alt+C", if (app->find_bar_) app->find_bar_->toggle_case());
        ADD("Find: Toggle Whole Word", "Alt+W", if (app->find_bar_) app->find_bar_->toggle_word());
        ADD("Find: Toggle Regular Expression", "Alt+R", if (app->find_bar_) app->find_bar_->toggle_regex());
        ADD("Find Next", "F3", app->find_again(false));
        ADD("Find Previous", "Shift+F3", app->find_again(true));
        ADD("Toggle Line Comment", "Ctrl+/", app->toggle_comment());
        ADD("Duplicate Line", "Ctrl+D", app->run_menu_command(CMD_DUPLICATE_LINE));
        ADD("Delete Line", "Ctrl+K", app->run_menu_command(CMD_DELETE_LINE));
        ADD("Move Line Up", "Alt+Up", app->run_menu_command(CMD_LINE_UP));
        ADD("Move Line Down", "Alt+Down", app->run_menu_command(CMD_LINE_DOWN));
        ADD("Join Lines", "Ctrl+Shift+J", app->edit_command(EC_JOIN));
        ADD("Insert Line Below", "Ctrl+Enter", app->edit_command(EC_OPEN_BELOW));
        ADD("Insert Line Above", "Ctrl+Shift+Enter", app->edit_command(EC_OPEN_ABOVE));
        ADD("Select Line", "Ctrl+L", app->edit_command(EC_SELECT_LINE));
        ADD("Go to Matching Bracket", "Ctrl+]", app->edit_command(EC_MATCH_BRACKET));
        ADD("Sort Lines (A to Z)", "", app->edit_command(EC_SORT_ASC));
        ADD("Sort Lines (Z to A)", "", app->edit_command(EC_SORT_DESC));
        ADD("Remove Duplicate Lines", "", app->edit_command(EC_UNIQUE));
        ADD("Trim Trailing Whitespace", "", app->edit_command(EC_TRIM));
        ADD("Convert Indentation to Spaces", "", app->edit_command(EC_TABS_TO_SPACES));
        ADD("Convert Indentation to Tabs", "", app->edit_command(EC_SPACES_TO_TABS));
        ADD("Uppercase", "", app->edit_command(EC_UPPER));
        ADD("Lowercase", "", app->edit_command(EC_LOWER));
        ADD("Title Case", "", app->edit_command(EC_TITLE));
        ADD("Toggle Auto-close Brackets and Quotes", "", { app->autopair_on_ = !app->autopair_on_; app->set_status_message(app->autopair_on_ ? "Auto-close brackets on" : "Auto-close brackets off"); });
        ADD("Complete Word", "Ctrl+Space", app->complete_word());
        ADD("Toggle Auto-complete", "", { app->autocomplete_on_ = !app->autocomplete_on_; app->ac_close(); app->set_status_message(app->autocomplete_on_ ? "Auto-complete on" : "Auto-complete off"); });
        ADD("Toggle Sidebar", "Ctrl+B", app->toggle_sidebar());
        ADD("Toggle Word Wrap", "Alt+Z", app->toggle_wrap());
        ADD("Toggle Indent Guides", "", { app->show_guides_ = !app->show_guides_; app->apply_editor_prefs(); });
        ADD("Toggle Current Line Marker", "", { app->show_line_marker_ = !app->show_line_marker_; app->apply_editor_prefs(); });
        ADD("Build", "F9", app->build_current());
        ADD("Set Build Command for This File Type...", "", app->set_build_command(false));
        ADD("Set Run Command for This File Type...", "", app->set_run_command());
        ADD("Run File", "F5", app->run_current());
        ADD("Run Command...", "", { app->show_run_pane(true); app->load_run_field(); app->run_pane_->focus_command(); });
        ADD("Stop Running Command", "Shift+F5", app->stop_run());
        ADD("Toggle Output Panel", "Ctrl+J", app->show_run_pane(!app->run_visible_));
        ADD("Clear Output", "", if (app->run_pane_) app->run_pane_->clear());
        ADD("Toggle Italics", "", { app->italics_ = !app->italics_; app->apply_font_changes(); app->set_status_message(app->italics_ ? "Italics on" : "Italics off"); });
        ADD("Toggle Bracket Matching", "", { app->match_brackets_ = !app->match_brackets_; app->apply_editor_prefs(); });
        ADD("Toggle Line Endings (LF / CRLF)", "", app->toggle_eol());
        {
            const std::vector<Encoding::Info>& encs = Encoding::all();
            for (size_t k = 0; k < encs.size(); ++k) {
                const std::string name = encs[k].name, label = encs[k].name + " (" + encs[k].group + ")";
                Palette::Command r;
                r.name = "Encoding: Reopen as " + label;
                r.run = [app, name]() { app->reopen_with_encoding(name); };
                v.push_back(r);
                Palette::Command s;
                s.name = "Encoding: Save as " + label;
                s.run = [app, name]() { app->set_save_encoding(name); };
                v.push_back(s);
            }
        }
        ADD("Increase Font Size", "Ctrl++", app->set_font_size(app->font_size_ + 1));
        ADD("Decrease Font Size", "Ctrl+-", app->set_font_size(app->font_size_ - 1));
        ADD("Reset Font Size", "Ctrl+0", app->set_font_size(DEFAULT_FONT_SIZE));
        ADD("Choose Editor Font...", "", app->choose_editor_font());
        ADD("Editor Font: Automatic", "", app->set_editor_font("auto"));
        for (size_t i = 0; i < mono_families_.size(); ++i) {
            const std::string fam = mono_families_[i];
            Palette::Command c;
            c.name = "Editor Font: " + fam;
            c.run = [app, fam]() { app->set_editor_font(fam); };
            v.push_back(c);
        }
        ADD("Choose Color Scheme...", "", app->choose_theme());
        ADD("Quit", "Ctrl+Q", app->try_quit());
#undef ADD
        for (const char* const* l = LANGUAGE_NAMES; *l; ++l) {
            Palette::Command c;
            const std::string lang = *l;
            c.name = "Language: " + lang;
            c.run = [app, lang]() { app->set_language(app->get_current_tab(), lang); };
            v.push_back(c);
        }
        return v;
    };
}

// ---------------------------------------------------------------------------
// word completion: Ctrl+Space completes the word before the caret from the words in all open files
// ---------------------------------------------------------------------------

// Ctrl+Space: complete now, from one letter on; a single match is inserted without asking.
void TextEditorApp::complete_word() { ac_open(true); }

void TextEditorApp::ac_timeout_cb(void* data) { static_cast<TextEditorApp*>(data)->ac_open(false); }

void TextEditorApp::ac_schedule() {
    Fl::remove_timeout(ac_timeout_cb, this);
    if (!(ac_popup_ && ac_popup_->visible())) Fl::add_timeout(0.35, ac_timeout_cb, this);
}

void TextEditorApp::ac_close() {
    Fl::remove_timeout(ac_timeout_cb, this);
    if (!ac_popup_ || !ac_popup_->visible()) return;
    const int px = ac_popup_->x(), py = ac_popup_->y(), pw = ac_popup_->w(), ph = ac_popup_->h();
    ac_popup_->hide();
    ac_all_.clear();
    ac_tab_ = nullptr;
    damage(FL_DAMAGE_ALL, px - 2, py - 2, pw + 4, ph + 4);
}

void TextEditorApp::ac_open(bool manual) {
    TabData* tab = get_current_tab();
    if (!tab || !ac_popup_ || FileChooser::active() || Dialogs::active() || (palette_ && palette_->visible())) return;
    if (!manual && (Fl::focus() != tab->editor || tab->buffer->selected())) return;
    Fl_Text_Buffer* buf = tab->buffer;
    const int caret = tab->editor->insert_position();
    if (!manual && caret < buf->length() && Completion::is_word_byte(static_cast<unsigned char>(buf->byte_at(caret)))) return;   // mid-word
    int start = caret;
    while (start > 0 && Completion::is_word_byte(static_cast<unsigned char>(buf->byte_at(start - 1)))) --start;
    const std::string prefix = buffer_range(buf, start, caret);
    if (prefix.empty()) { if (manual) set_status_message("Type the beginning of a word, then press Ctrl+Space"); return; }
    if (!manual && prefix.size() < 3) return;

    std::vector<std::string> texts, declared;
    int here = 0;
    size_t total = 0;
    for (size_t t = 0; t < open_tabs_.size(); ++t) {
        Fl_Text_Buffer* b = open_tabs_[t]->buffer;
        if (b->length() > 4 * 1024 * 1024 || total > 16u * 1024 * 1024) { texts.push_back(std::string()); continue; }
        char* raw = b->text();
        texts.push_back(raw ? raw : "");
        std::free(raw);
        total += texts.back().size();
        if (open_tabs_[t] == tab) here = static_cast<int>(t);
        if (texts.back().size() < 300 * 1024 && declared.size() < 20000) {
            const std::vector<Fuzzy::Symbol> syms = Fuzzy::find_symbols(open_tabs_[t]->language, texts.back(), 2000);
            for (size_t i = 0; i < syms.size(); ++i) declared.push_back(syms[i].name);
        }
    }
    const std::vector<std::string> found = Completion::candidates(texts, here, start, prefix, declared);
    if (found.empty()) { if (manual) set_status_message("No completions for \"" + prefix + "\""); ac_close(); return; }
    if (manual && found.size() == 1) { ac_all_ = found; ac_start_ = start; ac_accept(found[0]); return; }

    ac_all_ = found;
    ac_start_ = start;
    ac_built_len_ = prefix.size();
    ac_tab_ = tab;
    ac_popup_->set_items(found, prefix.size(), tab->editor->textfont(), std::max(11, tab->editor->textsize() - 1));
    int cx = 0, cy = 0;
    if (!tab->editor->position_to_xy(start, &cx, &cy)) { ac_close(); return; }
    const int lh = tab->editor->textsize() + 6;
    ac_popup_->place(cx - 8, cy + lh, cy - 2, w(), h() - STATUS_HEIGHT);
    ac_popup_->show();
    damage(FL_DAMAGE_ALL, ac_popup_->x() - 2, ac_popup_->y() - 2, ac_popup_->w() + 4, ac_popup_->h() + 4);
}

// Up/Down choose, Tab/Enter accept, Esc closes; anything that moves the caret away closes the list.
bool TextEditorApp::ac_key(int key, int state) {
    if (state & (FL_CTRL | FL_ALT | FL_META)) { if (key != FL_Control_L && key != FL_Control_R) ac_close(); return false; }
    switch (key) {
        case FL_Escape: ac_close(); return true;
        case FL_Down: ac_popup_->move(1); return true;
        case FL_Up: ac_popup_->move(-1); return true;
        case FL_Page_Down: ac_popup_->move(CompletionPopup::MAX_ROWS); return true;
        case FL_Page_Up: ac_popup_->move(-CompletionPopup::MAX_ROWS); return true;
        case FL_Tab: case FL_Enter: case FL_KP_Enter:
            if (key == FL_Tab && (state & FL_SHIFT)) { ac_close(); return false; }
            ac_accept(ac_popup_->selected());
            return true;
        case FL_Left: case FL_Right: case FL_Home: case FL_End: ac_close(); return false;
        default: return false;
    }
}

void TextEditorApp::ac_accept(const std::string& word) {
    TabData* tab = get_current_tab();
    ac_close();
    if (!tab) return;
    Fl_Text_Buffer* buf = tab->buffer;
    const int caret = tab->editor->insert_position();
    if (ac_start_ > caret) return;
    buf->replace(ac_start_, caret, word.c_str());
    tab->editor->insert_position(ac_start_ + static_cast<int>(word.size()));
    tab->editor->show_insert_position();
    tab->editor->take_focus();
    update_status_bar();
}

// after the editor handled a key: keep the list in step with the word before the caret
void TextEditorApp::ac_after_key() {
    TabData* tab = get_current_tab();
    if (!tab || tab != ac_tab_ || !ac_popup_ || !ac_popup_->visible()) { ac_close(); return; }
    Fl_Text_Buffer* buf = tab->buffer;
    const int caret = tab->editor->insert_position();
    if (caret <= ac_start_ || caret > buf->length()) { ac_close(); return; }
    const std::string prefix = buffer_range(buf, ac_start_, caret);
    for (size_t i = 0; i < prefix.size(); ++i)
        if (!Completion::is_word_byte(static_cast<unsigned char>(prefix[i]))) { ac_close(); return; }
    if (prefix.size() < ac_built_len_) { ac_close(); return; }
    if (caret < buf->length() && Completion::is_word_byte(static_cast<unsigned char>(buf->byte_at(caret)))) { ac_close(); return; }
    const std::vector<std::string> shown = Completion::narrow(ac_all_, prefix);
    if (shown.empty()) { ac_close(); return; }
    const int ox = ac_popup_->x(), oy = ac_popup_->y(), ow = ac_popup_->w(), oh = ac_popup_->h();
    ac_popup_->set_items(shown, prefix.size(), tab->editor->textfont(), std::max(11, tab->editor->textsize() - 1));
    int cx = 0, cy = 0;
    if (tab->editor->position_to_xy(ac_start_, &cx, &cy)) {
        const int lh = tab->editor->textsize() + 6;
        ac_popup_->place(cx - 8, cy + lh, cy - 2, w(), h() - STATUS_HEIGHT);
    }
    damage(FL_DAMAGE_ALL, std::min(ox, ac_popup_->x()) - 2, std::min(oy, ac_popup_->y()) - 2,
           std::max(ow, ac_popup_->w()) + 4, std::max(oh, ac_popup_->h()) + 4);
}
