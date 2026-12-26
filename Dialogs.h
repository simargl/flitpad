// Dialogs.h - Flitpad's own message, question and text-entry boxes. Like the file dialog they are
// drawn inside the main window in the application's colours (no FLTK fl_choice / fl_alert / fl_input).
//
//   Left / Right / Tab   move between the buttons     Enter   press the highlighted button
//   Esc                  the cancel button            click   press a button
#ifndef DIALOGS_H
#define DIALOGS_H

#include <functional>
#include <string>
#include <vector>

class Fl_Widget;
class Fl_Window;

namespace Dialogs {

// Shows `message` with the buttons (left to right) and returns the index of the one pressed.
// `primary` starts highlighted (Enter), `cancel` is what Esc or closing the window gives, `danger`
// (or -1) is drawn in red. Runs until the user answers.
int choice(Fl_Window* parent, const std::string& title, const std::string& message,
           const std::vector<std::string>& buttons, int primary, int cancel, int danger = -1);

// A message with a single OK button.
void alert(Fl_Window* parent, const std::string& message, const std::string& title = "Flitpad");

// Asks for one line of text; false if cancelled. The initial text is selected.
bool input(Fl_Window* parent, const std::string& title, const std::string& prompt, const std::string& initial,
           std::string& result, const std::string& ok_label = "OK");

// One row of a list or menu.
struct MenuItem {
    std::string label;
    std::string shortcut;          // shown on the right, e.g. "Ctrl+C" (or a short note in a list)
    bool enabled = true;           // false: greyed out, cannot be chosen
    bool divider_after = false;    // a thin line below this item (menus)
    MenuItem(const std::string& l = std::string(), const std::string& s = std::string(), bool e = true, bool d = false)
        : label(l), shortcut(s), enabled(e), divider_after(d) {}
};

// A list to choose from with OK / Cancel. `on_change` is called with the highlighted row each time it moves
// (to preview it). Returns the chosen row, or -1 if cancelled.
int pick(Fl_Window* parent, const std::string& title, const std::vector<MenuItem>& items, int initial,
         const std::function<void(int)>& on_change = std::function<void(int)>(), const std::string& ok_label = "OK");

// A popup menu with its top-left corner at (x, y) in the window. Returns the chosen row, or -1.
// Up / Down / Enter / Esc work as well as the mouse.
int menu(Fl_Window* parent, int x, int y, const std::vector<MenuItem>& items);

// The box or menu that is open now (the topmost), or nullptr. The main window paints it again after every update.
Fl_Widget* top();

// True while a box is open; the main window leaves its own shortcuts alone then.
bool active();

}  // namespace Dialogs

#endif
