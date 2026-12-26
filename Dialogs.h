// Dialogs.h - Flitpad's own message, question and text-entry boxes. Like the file dialog they are
// drawn inside the main window in the application's colours (no FLTK fl_choice / fl_alert / fl_input).
//
//   Left / Right / Tab   move between the buttons     Enter   press the highlighted button
//   Esc                  the cancel button            click   press a button
#ifndef DIALOGS_H
#define DIALOGS_H

#include <string>
#include <vector>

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

// True while a box is open; the main window leaves its own shortcuts alone then.
bool active();

}  // namespace Dialogs

#endif
