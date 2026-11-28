#ifndef CODE_EDITOR_H
#define CODE_EDITOR_H

#include <FL/Fl.H>
#include <FL/Fl_Text_Editor.H>
#include <functional>
#include <string>

// Fl_Text_Editor that exposes what FLTK 1.3 keeps protected.
class CodeEditor : public Fl_Text_Editor {
public:
    CodeEditor(int x, int y, int w, int h, const char* l = 0) : Fl_Text_Editor(x, y, w, h, l) {}

    // Buffer position nearest to the window coordinates (x, y), as the caret would
    // be placed by a click. xy_to_position() is protected in Fl_Text_Display.
    int position_at(int x, int y) const { return xy_to_position(x, y, CURSOR_POS); }

    // Called with the text of a *drop*; returns true if it was a list of files and has
    // been handled (the text is then not inserted). Ordinary Ctrl+V pastes never go here.
    std::function<bool(const std::string&)> on_drop;

    int handle(int event) override {
        // FLTK delivers a drop as FL_DND_RELEASE followed by FL_PASTE with the data, so
        // remember the release to tell a drop from a clipboard paste. (FL_DND_LEAVE is not
        // used to reset it: some FLTK versions send one between the two.)
        switch (event) {
            case FL_DND_ENTER:
            case FL_KEYBOARD:
            case FL_PUSH:
                dropping_ = false;
                break;
            case FL_DND_RELEASE:
                dropping_ = true;
                break;
            case FL_PASTE: {
                const bool was_drop = dropping_;
                dropping_ = false;
                if (was_drop && on_drop && Fl::event_text() &&
                    on_drop(std::string(Fl::event_text(), static_cast<size_t>(Fl::event_length()))))
                    return 1;
                break;
            }
            default:
                break;
        }
        return Fl_Text_Editor::handle(event);
    }

private:
    bool dropping_ = false;
};

#endif
