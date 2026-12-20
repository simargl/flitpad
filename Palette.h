// Palette.h - one overlay box for quick open, commands, go to line, go to symbol and
// search in files. What is typed selects the mode, as in most modern editors:
//
//     text      quick open: fuzzy file names (open files first)
//     > text    commands
//     : 120     go to line
//     @ text    go to symbol in the current file
//     ? text    search in files (press Enter to run it, Enter again to open a result)
//
// It is a plain child of the main window (like TabSwitcher), so no extra window is created.
// The owner supplies the data through `hooks`.
#ifndef PALETTE_H
#define PALETTE_H

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <functional>
#include <string>
#include <vector>

#include "Fuzzy.h"
#include "ProjectIndex.h"

class PaletteInput : public Fl_Input {
public:
    std::function<bool(int key, int state)> on_key;
    PaletteInput(int x, int y, int w, int h) : Fl_Input(x, y, w, h) {}
    int handle(int event) override {
        if (event == FL_KEYBOARD && on_key && on_key(Fl::event_key(), Fl::event_state())) return 1;
        return Fl_Input::handle(event);
    }
};

class Palette : public Fl_Group {
public:
    struct Command {
        std::string name;
        std::string shortcut;
        std::function<void()> run;
    };

    struct Hooks {
        std::function<std::vector<Command>()> commands;
        std::function<const std::vector<std::string>&()> files;      // relative to the root, for quick open
        std::function<std::vector<std::string>()> open_files;        // paths of the open tabs, current first
        std::function<void(const std::string&)> open_file;           // path from files()/open_files()
        std::function<std::vector<Fuzzy::Symbol>()> symbols;         // of the current file
        std::function<int()> line_count;                             // of the current file
        std::function<void(int line, int col)> goto_line;            // 1-based
        std::function<void(const std::string&, int)> open_at;        // path, 1-based line
        std::function<ProjectIndex::SearchResult(const std::string&)> search;
        std::function<void()> closed;                                // palette hidden: give the focus back
        std::string root_label;                                      // folder name, for the search hint
    };

    Hooks hooks;

    Palette();

    // Show with `text` already typed (for example ">" for commands).
    void open(const std::string& text, int window_w, int window_h);
    void close();
    bool is_open() const { return visible(); }

    int handle(int event) override;

protected:
    void draw() override;

private:
    struct Item {
        std::string title, detail, hint;
        std::vector<int> title_pos, detail_pos;   // matched characters to emphasise
        std::function<void()> run;                // empty: not selectable (a message)
    };

    enum Mode { FILES, COMMANDS, LINE, SYMBOLS, SEARCH };
    enum { ROW_H = 30, INPUT_H = 44, MAX_ROWS = 10, PAD = 6 };

    PaletteInput* input_;
    std::vector<Item> items_;
    int selected_, top_;
    int win_w_, win_h_;
    Mode mode_;
    std::string search_done_for_;
    std::vector<Item> search_items_;
    std::string search_note_;

    static void input_cb(Fl_Widget*, void* data);
    bool key(int key, int state);
    void set_text(const std::string& text);
    void refresh();
    void relayout();
    void move(int delta);
    void keep_visible();
    void accept();
    int rows_shown() const;
    int row_at(int ex, int ey) const;
    void add_file_item(std::vector<Item>& out, const std::string& path, const std::vector<int>& pos, const std::string& hint);
    void draw_marked(const std::string& text, const std::vector<int>& pos, int x, int y, int max_x, unsigned fg, unsigned hi,
                     int size, bool bold_title);
};

#endif
