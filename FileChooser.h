// FileChooser.h - Flitpad's own open / save dialog. It is drawn inside the main window (like the
// palette), needs no GTK and no FLTK file chooser, and fits text editing: type to filter the list,
// folders first, size and date columns, places on the left, and a switch that hides binary files.
//
//   type            filter the list (open) / name the file (save)
//   Up / Down       move through the list     Enter   open the file or folder / save
//   Backspace       on an empty box: parent folder   Alt+Up  parent folder
//   Ctrl+L          edit the folder path        Ctrl+H  show / hide hidden files (shown by default on Linux)
//   Ctrl+A          select every file (empty box)   Esc    cancel
//   a path typed in the box ("~/src/", "../x.txt") is followed
#ifndef FILE_CHOOSER_H
#define FILE_CHOOSER_H

#include <string>
#include <vector>

class Fl_Widget;
class Fl_Window;

namespace FileChooser {

enum Mode { OPEN_FILES, SAVE_FILE };

// Runs the dialog over `parent` and returns when it is closed; true if the user chose something
// (full paths in `out`). `dir` is the folder to start in, `name` the suggested file name when saving.
bool run(Fl_Window* parent, Mode mode, const std::string& title, const std::string& dir,
         const std::string& name, std::vector<std::string>& out);

// True while the dialog is open; the main window leaves its own shortcuts alone then.
bool active();

// The dialog's widget while it is open (the main window repaints it on top after every update), else nullptr.
Fl_Widget* top();

}  // namespace FileChooser

#endif
