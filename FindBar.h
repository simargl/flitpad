// FindBar.h - find and replace inside the main window, as in current code editors: a small
// bar floating at the top right of the editor. Typing searches as you go, every match is
// outlined in the text and ticked on the scrollbar, and the bar shows "3 of 12".
//
//   Enter / Shift+Enter   next / previous match        F3 / Shift+F3 also work with the bar closed
//   Alt+C / Alt+W / Alt+R match case / whole word / regular expression
//   Esc                   close (the match stays selected)
//   in the replace box    Enter replaces this match, Ctrl+Enter replaces all in this file,
//                         Ctrl+Shift+Enter (or the "All files" button) replaces in every open file
//
// Regular expressions are matched line by line; the replacement may use $1, $2, $&.
#ifndef FIND_BAR_H
#define FIND_BAR_H

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "FindEngine.h"

class CodeEditor;

class FindInput : public Fl_Input {
public:
    std::function<bool(int key, int state)> on_key;
    FindInput(int x, int y, int w, int h) : Fl_Input(x, y, w, h) {}
    int handle(int event) override {
        if (event == FL_KEYBOARD) {
            const int key = Fl::event_key(), state = Fl::event_state();
            if (on_key && on_key(key, state)) return 1;
            // Fl_Input has Emacs-style Ctrl keys (Ctrl+H is backspace, Ctrl+F forward ...). The editor's
            // own shortcuts win here, so Ctrl+F / Ctrl+H / Ctrl+P ... still work with the focus in the bar.
            if ((state & FL_CTRL) && !(state & FL_ALT) && key < 128 && key > 0 && std::strchr("fhpbgnwqosdk/", key)) return 0;
        }
        return Fl_Input::handle(event);
    }
};

class FindBar : public Fl_Group {
public:
    struct Hooks {
        std::function<CodeEditor*()> editor;                 // the current editor (may be null)
        std::function<void(const std::string&)> message;     // status bar line
        std::function<void()> closed;                        // bar hidden: give the focus back
        std::function<std::vector<CodeEditor*>()> all_editors;   // the editors of every open file
    };
    Hooks hooks;

    FindBar();
    ~FindBar();

    // Show the bar. The search box is filled from the selection (or the word at the caret).
    void open(bool replace_mode);
    void close();
    bool is_open() const { return visible(); }

    // Keep the bar at the top right of the area [x, x+w) below `y`.
    void place(int area_x, int area_y, int area_w);

    void find_again(bool backwards);     // F3: works with the bar closed
    void toggle_case();
    void toggle_word();
    void toggle_regex();

    void buffer_changed();               // the current editor's text changed
    void editor_switched();              // another tab is current
    void sync_editor();                  // editor_switched() if the current editor is not the one shown
    void detach(CodeEditor* ed);         // the editor is going away
    void apply_theme();
    bool has_query() const;

    int handle(int event) override;

protected:
    void draw() override;

private:
    enum Part { NONE, CHEVRON, T_CASE, T_WORD, T_REGEX, PREV, NEXT, CLOSE, REPLACE, REPLACE_ALL, REPLACE_FILES };
    struct Rect { int x, y, w, h; Rect(int x_ = 0, int y_ = 0, int w_ = 0, int h_ = 0) : x(x_), y(y_), w(w_), h(h_) {} bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; } };

    FindInput* find_in_;
    FindInput* repl_in_;
    FindEngine::Options opts_;
    std::vector<FindEngine::Match> matches_;
    std::string error_;
    bool truncated_, dirty_, replace_mode_;
    int cur_;            // index of the match that is selected, or -1
    int anchor_;         // where an incremental search starts looking
    int hover_, pressed_;
    int area_x_, area_y_, area_w_;
    CodeEditor* shown_in_;   // the editor that has our matches attached

    Rect chevron_r_, field1_, field2_, case_r_, word_r_, regex_r_, count_r_, prev_r_, next_r_, close_r_, repl_r_, repl_all_r_, repl_files_r_;

    static void input_cb(Fl_Widget*, void* data);
    static void timer_cb(void* data);
    bool find_key(int key, int state);
    bool repl_key(int key, int state);
    void relayout();
    Part part_at(int ex, int ey) const;
    void activate(Part p);
    void recompute(bool select_nearest);
    void attach(CodeEditor* ed);
    void select_match(int index);
    void go(bool backwards);
    void replace_one();
    void replace_all();
    void replace_in_all_files();
    void set_replace_mode(bool on);
    int index_of_selection(CodeEditor* ed) const;
    std::string count_text(bool& bad) const;
    void draw_button(const Rect& r, Part p, bool active);
    void flash(const std::string& msg);
    CodeEditor* editor() const;
};

#endif
