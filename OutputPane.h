// OutputPane.h - the panel under the editor that shows what a command prints.
//   header: [Run] [command line .........................] status   Stop/Run  Clear  Close
//   body:   the output (read-only, selectable); lines with "file:line:col" open that place on a double-click
#ifndef OUTPUT_PANE_H
#define OUTPUT_PANE_H

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <functional>
#include <string>

class FindInput;
class OutputView;

class OutputPane : public Fl_Group {
public:
    static const int HEADER_H = 34;

    struct Hooks {
        std::function<void(const std::string&)> run;        // Enter in the command line, or the Run button
        std::function<void()> stop;
        std::function<void()> close;
        std::function<void()> editor_focus;                 // give the keyboard back to the editor
        std::function<void(const std::string&)> activate;   // double-click on a line of output
    };
    Hooks hooks;

    OutputPane();
    ~OutputPane();

    void place(int x, int y, int w, int h) { resize(x, y, w, h); }
    void set_command(const std::string& command);
    std::string command() const;
    void focus_command();
    bool command_has_focus() const;

    void clear();
    void append(const std::string& text);        // program output, already cleaned
    void append_note(const std::string& text);   // our own lines ("$ make", "[exit 0]"), muted
    void set_running(bool running);
    void set_status(const std::string& text);
    void set_font(int font, int size);
    void apply_theme();

    int handle(int event) override;

protected:
    void draw() override;
    void resize(int x, int y, int w, int h) override;

private:
    enum Part { NONE, RUN_STOP, CLEAR, CLOSE };
    FindInput* input_;
    OutputView* view_;
    bool running_;
    std::string status_;
    Part hover_;
    void layout_children();
    Part part_at(int ex, int ey) const;
    void button_rect(Part p, int& bx, int& by, int& bw, int& bh) const;
};

#endif
