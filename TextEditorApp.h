#ifndef TEXT_EDITOR_APP_H
#define TEXT_EDITOR_APP_H

#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Browser.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Pixmap.H>
#include <string>
#include <vector>

#include "CustomTabs.h"
#include "SessionFile.h"
#include "ColorSchemes.h"

class TextEditorApp;
class FindBar;
class TabSwitcher;
class StatusBar;
class Palette;
class Splitter;
struct TabData;

class CustomFileBrowser : public Fl_Browser {
public:
    TextEditorApp* app_;
    Fl_Pixmap* folder_icon_;
    Fl_Pixmap* file_icon_;
    int sb_hover_ = 0;      // 1: vertical scrollbar under the mouse, 2: horizontal

    CustomFileBrowser(int x, int y, int w, int h, TextEditorApp* app, const char* l = 0);
    virtual ~CustomFileBrowser();
    int handle(int event) override;

protected:
    void draw() override;   // after the browser: its scrollbars repainted in the slim style
    // a little air around every row
    int item_height(void* item) const override { return Fl_Browser::item_height(item) + 8; }
    void item_draw(void* item, int X, int Y, int W, int H) const override { Fl_Browser::item_draw(item, X + 6, Y + 4, W - 6, H - 8); }
};

class TextEditorApp : public Fl_Double_Window {
public:
    enum { STYLE_COUNT = 46 };  // must equal Highlighter::TOTAL_STYLE_COUNT: 23 styles + 23 icon twins

    CustomFileBrowser* file_browser_ = nullptr;
    CustomTabs* tabs_ = nullptr;
    StatusBar* status_bar_ = nullptr;
    Fl_Box* sidebar_header_ = nullptr;
    Splitter* splitter_ = nullptr;
    Palette* palette_ = nullptr;
    std::string current_dir_;
    std::vector<TabData*> open_tabs_;
    int font_size_;

    FindBar* find_bar_ = nullptr;

    SessionFile session_;            // ~/.flitpad_session: [settings] and [recent]
    std::string icon_font_name_;     // optional user override (icon_font=...)
    bool icon_font_resolved_;        // icon font lookup done (it runs on first use)
    std::string font_name_;          // font_name= from the session file
    Fl_Font font_regular_, font_bold_, font_italic_, font_bold_italic_;
    Fl_Font icon_font_;              // -1 until an icon font was found
    bool dark_theme_;
    TabSwitcher* switcher_;          // Ctrl+Tab list
    std::vector<TabData*> switcher_tabs_;

    struct FontFace {
        std::string name;
        int attr;                    // 1 = bold, 2 = italic
        Fl_Font index;
    };
    std::vector<FontFace> font_faces_;
    bool fonts_listed_;
    std::string window_title_;
    bool checking_changes_;

    static Fl_Text_Editor::Style_Table_Entry style_table_[STYLE_COUNT];

    TextEditorApp(int width, int height, const char* title);
    virtual ~TextEditorApp();

    // files and tabs
    void set_current_dir(const std::string& dir);
    void load_directory(const std::string& dir);
    void open_file(const std::string& path);
    void open_file(const std::string& path, bool focus_editor);
    void open_file_dialog();
    void new_file();
    void save_current_file();
    void save_current_file_as();
    bool save_tab(TabData* tab);
    bool save_tab_as(TabData* tab);
    void close_current_tab();
    bool close_tab(TabData* tab);
    void try_quit();

    void rename_selected_file();
    void delete_selected_file();
    void new_file_in_sidebar();

    TabData* get_current_tab();
    TabData* tab_for_editor(Fl_Text_Editor* editor);
    TabData* tab_for_group(Fl_Widget* group);
    void update_tab_label(TabData* tab);
    void update_window_title();
    void update_status_bar();
    void set_status_message(const std::string& message);

    // editing
    void goto_line();
    void toggle_comment();
    void set_font_size(int size);
    void resolve_icon_font();
    void apply_theme();
    void choose_theme();
    void set_scheme(const ColorSchemes::Scheme* scheme);
    void check_external_change(TabData* tab);
    void reload_tab(TabData* tab);
    bool open_dropped(const std::string& text);
    const ColorSchemes::Scheme* active_scheme() const;
    void rebuild_style_table();
    void ensure_font_list();
    bool resolve_font(const std::string& name);
    void apply_font_changes();
    void show_tab_switcher(bool backwards);
    void commit_tab_switcher();
    void activate_tab(TabData* tab);
    void show_context_menu();
    void show_sidebar_menu();
    void show_tab_menu(Fl_Widget* group);
    void run_menu_command(int command);

    // find / replace
    void show_find_bar(bool replace_mode);
    void find_again(bool backwards);

    int handle(int event) override;
    void resize(int X, int Y, int W, int H) override;
    void draw() override;

    // window chrome
    bool sidebar_visible_ = true;
    int sidebar_w_ = 230;
    bool show_guides_ = true, show_line_marker_ = true, match_brackets_ = true;
    void layout();
    void toggle_sidebar();
    void set_sidebar_width(int width);
    void update_sidebar_header();
    void apply_editor_prefs();

    // command palette, quick open, go to symbol, search in files
    std::vector<std::string> file_cache_;
    std::string file_cache_root_;
    long file_cache_time_ = 0;
    void setup_palette();
    void show_palette(const std::string& text);
    void refresh_file_cache(bool force);
    void goto_line_col(int line, int col);
    void open_file_at(const std::string& path, int line);
    void status_clicked(int segment);
    void toggle_wrap();
    void toggle_eol();
    void set_language(TabData* tab, const std::string& language);
    void complete_word();

    std::string get_absolute_path(const std::string& path);   // lexical: makes absolute, removes ./ and ../
    std::string canonical_path(const std::string& path);      // file identity: symlinks resolved
    std::string get_session_file_path();
    std::string get_command_file_path();
    std::string get_lock_file_path();

    void save_session();
    void load_session();

    // callbacks
    static void poll_commands_cb(void* data);
    static void style_update_cb(int pos, int n_inserted, int n_deleted, int n_restored, const char* deleted_text, void* cb_arg);
    static void buffer_modified_cb(int pos, int n_inserted, int n_deleted, int n_restored, const char* deleted_text, void* cb_arg);
    static void restyle_timeout_cb(void* data);
    static void restyle_tab(TabData* tab);
    static void deferred_close_cb(void* data);
    static void deferred_tab_action_cb(void* data);
    static void external_change_cb(void* data);
    static void tabs_cb(Fl_Widget* w, void* data);
    static void browser_cb(Fl_Widget* w, void* data);
    static void window_close_cb(Fl_Widget* w, void* data);

    // editor key bindings
    static int kf_smart_enter(int key, Fl_Text_Editor* e);
    static int kf_tab(int key, Fl_Text_Editor* e);
    static int kf_shift_tab(int key, Fl_Text_Editor* e);

private:
    TabData* create_tab(const std::string& path, const std::string& name, const std::string& content,
                        bool untitled, bool crlf);
    void configure_editor(TabData* tab);
    void apply_language(TabData* tab);
    void destroy_tab(TabData* tab);
    bool write_tab_to_disk(TabData* tab);
    void schedule_close(Fl_Widget* group);
    void run_tab_command(TabData* tab, int command);
    bool path_in_use(const std::string& path, const TabData* ignore);
    std::string resolve_palette_path(const std::string& p) const;
    std::string palette_display_path(const std::string& absolute) const;
};

#endif // TEXT_EDITOR_APP_H
