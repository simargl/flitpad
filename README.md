# Flitpad 📝

**Flitpad** is a lightweight, fast text editor for developers, written in C++ with FLTK. Its default look is the dark **Monokai** colour scheme, and you can switch to any of six built-in schemes, light or dark.

<p align="center">
  <img src="screenshots/editor-dark.png" alt="Flitpad with the dark Monokai scheme, searching for a word" width="860">
</p>

<table>
  <tr>
    <td width="50%"><img src="screenshots/run-light.png" alt="Run panel on a light scheme"><br><sub><b>Run panel</b> (F5), light scheme</sub></td>
    <td width="50%"><img src="screenshots/run-error-dark.png" alt="Compiler error in the run panel"><br><sub><b>Errors are coloured</b>; double-click one to jump to it</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="screenshots/palette-dark.png" alt="Quick open"><br><sub><b>Quick open</b> and command palette (Ctrl+P)</sub></td>
    <td width="50%"><img src="screenshots/open-dialog-dark.png" alt="Open file dialog"><br><sub><b>Open dialog</b> drawn inside the window</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="screenshots/theme-dialog-dark.png" alt="Theme picker"><br><sub><b>Every dialog</b> shares one look, with hover and press effects</sub></td>
    <td width="50%"><img src="screenshots/tab-buttons-dark.png" alt="Tab bar buttons with a tooltip"><br><sub><b>Open, Save, Run and Search</b> buttons in the tab bar</sub></td>
  </tr>
  <tr>
    <td colspan="2"><img src="screenshots/autocomplete-dark.png" alt="Auto-complete list and the Symbols section in the sidebar" width="50%"><br><sub><b>Auto-complete</b> from all open files, and the <b>Symbols</b> section in the sidebar</sub></td>
  </tr>
</table>

---

## ✨ Features

* **Multi-tab editing** – open several files at once; middle-click a tab to close it.
* **Syntax highlighting** for C, C++, C#, Java, JavaScript, TypeScript, Go, Rust, Zig, Vala, Python, Nim, PHP, Ruby, Perl, Lua, Kotlin, Swift, Dart, Scala, Groovy, Objective-C, Haskell, R, Julia, SQL, Shell, PowerShell, Windows batch files, Dockerfile, Makefile, CMake, HTML/XML/SVG (with embedded `<script>`/`<style>`), CSS/SCSS, JSON, YAML, TOML, INI, diff and **Markdown** (about 40 languages; the file type is picked from the extension, the file name such as `Dockerfile` or `Rakefile`, or a `#!` line, and can be changed in the palette with "Language: ..."). Functions and classes of these languages also show up in the Symbols panel and in `Ctrl+Shift+O`.
* **Markdown highlighting** – headings (ATX and setext), **bold**, *italic*, ~~strikethrough~~, `inline code`, fenced code blocks highlighted in their own language (` ```cpp `), links, images, bare URLs, lists and task lists, block quotes, tables, horizontal rules, HTML comments and YAML front matter. Markdown and plain-text files soft-wrap.
* **Right-click menu** – just the essentials: Undo, Redo, Cut/Copy/Paste, Select All, Toggle Comment and **Theme...** (entries that need a selection are greyed out otherwise). Right-click moves the caret unless you click inside the selection. Everything else has a shortcut (see below).
* **Sidebar menu** (right-click) – New File, Rename, Delete, Copy Path, Refresh.
* **Tab menu** (right-click a tab) – Close, Close Others, Close All, Copy Full Path. Middle-click closes a tab.
* **Smart editing** – auto-indent, extra indent after `{ ( [` (and `:` in Python/YAML), `{|}` splits into an indented block, Tab/Shift+Tab indent and outdent whole selections, Markdown lists/quotes continue on Enter (Enter on an empty item ends the list), comment toggle for every language that has line comments.
* **File browser sidebar** – open, create, rename (`F2`) and delete (`Delete`) files; `../` navigates up. Keys only act on the sidebar while it has focus.
* **Find & Replace bar** – `Ctrl+F` / `Ctrl+H` open a bar at the top right of the editor instead of a dialog. It searches as you type, outlines every match in the text and marks them on the scrollbar, and shows "3 of 12". Toggles for match case (`Alt+C`), whole word (`Alt+W`) and regular expressions (`Alt+R`; matched line by line, the replacement may use `$1`, `$2`, `$&`). `Enter` / `Shift+Enter` go to the next / previous match, `F3` / `Shift+F3` also work with the bar closed, `Esc` closes it. In the replace box `Enter` replaces this match and `Ctrl+Enter` replaces all (one fast edit); the **All files** button (or `Ctrl+Shift+Enter`) replaces in every open file; each file gets one undo step (`Ctrl+Z` in that tab). The box is filled from the selection or the word at the caret.
* **Symlink-safe** – a file is identified by its real path, so opening it through a symlinked directory (or a symlink to the file) never creates a second tab; the same applies to session restore.
* **Encodings** – the Geany set: UTF-8, UTF-8 with BOM, UTF-16 and UTF-32 (LE/BE, with BOM), about 35 single-byte encodings built in (ISO-8859-1…16 family, Windows-125x, KOI8-R/U, IBM/DOS code pages, Mac Roman/Cyrillic, TIS-620, Windows-874) and the East Asian ones (GB18030, GBK, GB2312, Big5, Big5-HKSCS, Shift_JIS, EUC-JP, ISO-2022-JP, EUC-KR, UHC) plus UTF-7 through the system's iconv / Windows code pages. Files are detected when opened (BOMs, valid UTF-8, Cyrillic heuristic, else Windows-1252) and saved back the way they were, so opening and saving never changes a file's bytes apart from your edits. The status bar shows the encoding (click it for the list); the palette (`Encoding: Reopen as …` / `Encoding: Save as …`) reopens a file with another encoding when the guess was wrong or changes what it is saved as. Characters an encoding can't hold stop the save with a message instead of being lost.
* **Safe file handling** – CRLF files stay CRLF, binary files are refused, new files are saved under their own name (`untitled`, `untitled_1`, ...) without a dialog and never overwrite an existing file (use Save As to choose a name), unsaved-changes prompts on close/quit.
* **Session restoration** – tabs, active file and window geometry come back after a restart.
* **Reloads on outside changes** – if another program changes the open file, Flitpad reloads it (or asks first when you have unsaved edits).
* **Drag and drop** – drop files (or a folder) onto the editor or the sidebar to open them.
* **Status bar** – line/column, selection size, line ending, language and path; follows the cursor on every key and click.
* **Dark title bar on Windows** – when Windows is set to dark mode for apps (Settings > Personalization > Colors), the window frame of Flitpad and its dialogs is dark too, and follows the setting while Flitpad is running. (Windows 10 version 2004 or later.)
* **Modern flat look** – a flat tab bar with Open, Save, Run/Stop and Search buttons at its left end (tooltips show the shortcuts; Save dims when there is nothing to save) and a close button on each tab, a dot while there are unsaved changes, drag a tab to reorder it, `+` for a new file, the wheel scrolls it when there are many), slim scrollbars, flat buttons and inputs, a quiet line-number gutter, and a status bar whose Line/Column, line-ending and language segments are clickable.
* **Own open / save dialog** – no GTK and no FLTK file chooser: a dialog drawn inside the window with places (project, home, desktop ...), folders first, size and date columns you can sort, and a switch that hides binary files ("Text files" / "All files"). Type to filter the list, `Up` / `Down` and `Enter` to choose, `Backspace` (empty box) or `Alt+Up` for the parent folder, `Ctrl+H` shows or hides hidden files (shown from the start on Linux), `Ctrl+L` edits the folder path, `Ctrl+A` selects every file; type a path such as `~/src/` or `../x.txt` to go there. Several files can be opened at once; Save As warns before replacing a file. On Linux the folders bookmarked in GTK file managers (`~/.config/gtk-3.0/bookmarks`) are listed under the places.
* **Command palette and quick open** – one box for everything: `Ctrl+P` fuzzy-finds files in the sidebar's folder (open files first), `>` runs a command, `:` goes to a line, `@` goes to a symbol in the current file (functions, classes, headings; found with simple per-language rules, so approximate), `?` searches the text of all files in the folder (Enter runs the search, Enter again opens a result). Typing a prefix in the box switches mode.
* **Run command and output panel** – `F5` runs the current file (or a command you typed) in a panel under the editor, `Shift+F5` stops it, `Ctrl+J` shows or hides the panel, and `Esc` hides it while it has the keyboard. Open files are saved first. The command line is a shell command; `%f` is the file, `%d` its folder, `%n` its name, `%e` the name without extension (paths are quoted for you). Known file types have a default (`python3 %f`, `cc -Wall -o %e %f && ./%e`, `make` for a Makefile ...); the command you run is remembered per file type. Output streams in as it comes, with errors and warnings coloured; double-click a line such as `src/a.cpp:12:5: error: ...` (also Python tracebacks and MSVC messages) to open that place. Stopping ends the whole process tree.
* **Build command per file type** – `F9` builds the current file in the same panel, without touching the Run command. By default a project file near the file decides (a `Makefile` gives `make`, then `CMakeLists.txt`, `Cargo.toml`, `go.mod`; looked for in the file's folder and up to three folders above, and the command runs where it was found); otherwise the compiler or syntax checker for the type (`cc -Wall -o %e %f`, `javac %f`, `python3 -m py_compile %f`, `bash -n %f` ...). Set your own from the palette ("Set Build Command for This File Type..." and "Set Run Command for This File Type..."; an empty answer goes back to the default). For a type with no default `F9` asks for a command once. Your commands run in the file's folder and are remembered per extension.
* **Symbols in the sidebar** – under the file list, the functions, classes and headings of the current file (same scanner as `@`). Click a row to jump there; the row of the symbol the caret is in stays selected. Drag the divider to resize, click the "SYMBOLS" header to collapse (palette: Toggle Symbols Panel). Hidden for files without symbols.
* **Undo and redo** – every tab has its own history: `Ctrl+Z` steps back a word or a line at a time, `Ctrl+Y` / `Ctrl+Shift+Z` step forward again, and switching tabs does not lose either. (FLTK's built-in undo is a single step for the file edited last, so Flitpad keeps its own.)
* **Selection** – the selection colour is a clear tint of the scheme's blue (schemes that only defined a faint grey get one), and dragging with the mouse selects up to the nearest letter boundary: past the middle of a letter includes it.
* **Line and text tools** – `Ctrl+Enter` / `Ctrl+Shift+Enter` open a line below / above, `Ctrl+L` selects the line (repeat to extend), `Ctrl+Shift+J` joins lines, `Ctrl+]` jumps to the matching bracket, `Ctrl+Backspace` / `Ctrl+Delete` delete a word. Brackets and quotes close themselves (`(` gives `()`, typing `)` steps over it, Backspace removes an empty pair, a selection gets wrapped; palette: Toggle Auto-close Brackets and Quotes). From the palette: sort lines (A to Z / Z to A), remove duplicate lines, trim trailing whitespace, convert indentation to spaces or tabs, uppercase / lowercase / title case.
* **Editor aids** – current-line marker, matching-bracket outline, indent guides (each can be switched off from the palette), auto-complete: a list under the caret after three typed letters (or `Ctrl+Space` from one letter), made of the words and declared names in all open files; `Up`/`Down` choose, `Tab`/`Enter` accept, `Esc` closes (palette: Toggle Auto-complete), `Alt+Z` word wrap, `Ctrl`+mouse wheel zoom.
* **Sidebar** – drag the edge to resize it, `Ctrl+B` hides and shows it.
* **Window title** – shows the file name and a `*` while there are unsaved changes.
* **Single instance** – opening a file from a file manager hands it to the running window and raises it.
* **Themes** – right-click in the editor and choose *Theme...* to pick a colour scheme; it previews as you select, Cancel restores the old one. Built-in: Monokai (the default), Oblivion, Solarized Dark, Tomorrow Night, Solarized Light, Tomorrow.
* **Ctrl+Tab switcher** – a list of the open files in the middle of the window, in tab order, with full paths. Keep Ctrl held: Tab moves down, Shift+Tab moves up (the first press already moves from the current file). Release Ctrl to switch to the selected file, press Esc to cancel, or click an entry.
* **Zoom** – `Ctrl +` / `Ctrl -` / `Ctrl 0`. The font size is saved on exit and restored on start.
* **Icon glyphs** – FontAwesome and Nerd Font icons (Unicode private-use characters) are drawn with an installed icon font, in the colour of the surrounding syntax.

---

## 🛠️ Requirements

* A C++11 compiler (`g++`, `clang++`)
* FLTK 1.3+ development libraries (`fltk-config` in `PATH`)
* Cairo / X11 development headers (Linux)

## 🚀 Building

```bash
git clone https://github.com/simargl/flitpad.git
cd flitpad
make            # build ./flitpad (-O2, unused code dropped, stripped)
make LTO=1      # optional: link-time optimisation, a few percent smaller still
make SMALL=0    # keep symbols and unused code, for debugging
make test       # unit tests for the highlighter and editing logic (no FLTK needed)
sudo make install
```

**Windows:** install [MSYS2](https://www.msys2.org/) (MinGW-w64 64-bit shell) with `mingw-w64-x86_64-gcc`, `make` and FLTK 1.3, then run `make`; the result is `flitpad.exe`. `.github/workflows/makefile.yml` shows the exact steps used to build the releases (a static, self-contained `.exe`).

**Releases:** each release has the Linux AppImage and a portable Windows `.exe`.

---

## ⌨️ Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| **Ctrl + N** | New file |
| **Ctrl + O** | Open file(s) |
| **Ctrl + S** | Save (new files are saved as `untitled` etc., no dialog) |
| **Ctrl + Shift + S** | Save As |
| **Ctrl + W** / middle-click tab | Close tab |
| **Ctrl + Q** | Quit |
| **Ctrl + F** / **Ctrl + H** | Find / Replace bar |
| **Alt + C** / **Alt + W** / **Alt + R** | In the find bar: match case / whole word / regular expression |
| **F3** / **Shift + F3** | Find next / previous |
| **Ctrl + P** | Quick open: fuzzy file finder |
| **Ctrl + Shift + P** / **F1** | Command palette |
| **Ctrl + G** | Go to line |
| **Ctrl + Shift + O** | Go to symbol in the file |
| **Ctrl + Shift + F** | Search in files |
| **Ctrl + Space** | Complete the word before the caret |
| **Ctrl + Z** / **Ctrl + Y** (or **Ctrl + Shift + Z**) | Undo / redo (per tab) |
| **Ctrl + B** | Show / hide the sidebar |
| **Alt + Z** | Toggle word wrap |
| **Ctrl + /** | Toggle line comment |
| **Ctrl + D** / **Ctrl + K** | Duplicate / delete line(s) |
| **Ctrl + Enter** / **Ctrl + Shift + Enter** | New line below / above |
| **Ctrl + L** | Select line (repeat to extend) |
| **Ctrl + Shift + J** | Join lines |
| **Ctrl + ]** | Go to matching bracket |
| **Ctrl + Backspace** / **Ctrl + Delete** | Delete word left / right |
| **Alt + Up** / **Alt + Down** | Move line(s) up / down |
| **Tab** / **Shift + Tab** | Indent / outdent (selection aware) |
| **Ctrl + Tab** / **Ctrl + Shift + Tab** | Open the file switcher and move down / up; release Ctrl to switch |
| **Ctrl + =** / **Ctrl + -** / **Ctrl + 0**, **Ctrl + wheel** | Zoom in / out / reset |
| **F2** *(sidebar)* | Rename selected file |
| **Delete** *(sidebar)* | Delete selected file |

---

## ⚙️ Settings and session: `~/.flitpad_session`

Everything Flitpad remembers is in this one file, rewritten when you quit. It has two tags:

```
[settings]
active_file=/home/me/notes.md
dark_scheme=monokai
font_name=auto
font_size=17
light_scheme=solarized-light
theme=dark
window=100,100,1200,800

[recent]
/home/me/project/main.cpp
/home/me/notes.md
```

`[recent]` lists the files that were open when you quit, in tab order; they are reopened on the next start (files that no longer exist are skipped, and new unsaved files are not stored).

| Key | Meaning |
| :--- | :--- |
| `theme` | `dark` or `light`; set by the *Theme...* dialog |
| `dark_scheme` | `monokai`, `oblivion`, `solarized-dark` or `tomorrow-night`; set by the *Theme...* dialog |
| `light_scheme` | `solarized-light` or `tomorrow`; set by the *Theme...* dialog |
| `font_name` | Editor font family, e.g. `DejaVu Sans Mono`. Default `auto`: on Windows the first installed of Cascadia Mono, Cascadia Code, JetBrains Mono, Consolas, Lucida Console; on macOS SF Mono, Menlo, Monaco; on Linux the system's monospace font. Use `Courier New` for the old Windows look. Easiest to change with the command palette: **Choose Editor Font...** An unknown name falls back to the default and is kept. |
| `ui_font` | *(optional)* font family for tabs, sidebar, status bar and dialogs. Default: Segoe UI on Windows, Helvetica Neue on macOS, the system's sans font on Linux. `ui_font=system` keeps FLTK's own. Takes effect after a restart. |
| `font_size` | 9–40, changed with `Ctrl +` / `Ctrl -` |
| `window` | `x,y,width,height` |
| `sidebar` / `sidebar_width` | `1` or `0`; width in pixels (140–600) |
| `run_<ext>` (e.g. `run_py`), `build_<ext>`, `run_height` | The command F5 / F9 runs for files of that extension; the output panel's height |
| `indent_guides`, `line_marker`, `bracket_match`, `italics` | `1` or `0`; toggled from the command palette (`italics` is off by default) |
| `recovery`, `recovery_interval` | Crash recovery on (`1`) or off (`0`); seconds between snapshots (default `5`). Unsaved text is kept in `~/.flitpad_recovery/` and reopened after a crash; the folder is emptied on a normal quit |
| `active_file` | The tab that was selected |
| `icon_font` | *(optional)* exact name of the font for icon glyphs, e.g. `Font Awesome 6 Free` |

Older files are migrated automatically: the previous `~/.flitpad_session` format and `~/.flitpad_config` (which is removed after its values have been folded in). The two small files `~/.flitpad_lock` and `~/.flitpad_commands` are not settings: they let a second `flitpad file.txt` hand the file to the running window.

Icon glyphs: without `icon_font`, Flitpad picks the first installed of FontAwesome 4, Font Awesome 5/6 Free (Solid), Symbols Nerd Font, any "… Nerd Font", the first time a file with icon glyphs is shown (the status bar says which). This needs an FLTK build with Xft, the default on most Linux distributions.

## 🎨 Colour schemes

The schemes are in `ColorSchemes.cxx` (each uses the published palette of its scheme). A scheme gives each syntax role a colour: keywords, strings, numbers, functions, types, preprocessor, escapes, operators, comments, plus the Markdown accents; add one by adding an entry to the table.

**Why some colours are slightly different from the scheme's values:** FLTK's text widget replaces any style colour whose luminance is too close to the background's with plain white (or black on a light background). `ColorMath::ensure_contrast()` keeps each hue and moves it just far enough to survive; colours that are already fine are untouched.

Not implemented (FLTK 1.3 has no support for them): current-line highlight, bracket matching colours, and the scheme's selection *text* colour.

## 🧱 Source layout

| File | Purpose |
| :--- | :--- |
| `TextEditorApp.*` | Main window, tabs, sidebar, file I/O, key handling |
| `Highlighter.*` | Language detection and syntax highlighting (toolkit independent) |
| `EditHelpers.*` | Auto-indent, list continuation, comment toggle, auto-pairing, line and text transforms (toolkit independent) |
| `Theme.h`, `ColorSchemes.*`, `ColorMath.h` | The active colour scheme, the scheme table, contrast maths (all but `Theme.h` toolkit independent) |
| `SessionFile.*`, `Settings.*` | `~/.flitpad_session`: `[settings]` and `[recent]` (toolkit independent) |
| `IconFont.*` | Icon-font selection (toolkit independent) |
| `TabSwitcher.h` | The Ctrl+Tab list |
| `NativeTheme.*` | Dark title bar from the Windows app-mode setting (does nothing on other systems) |
| `TextFile.*` | Reading/writing text files: CRLF, binary and size checks, modification time (toolkit independent) |
| `PathUtil.*` | Canonical (symlink-resolved) file identity (toolkit independent) |
| `DialogStyle.*` | The panel and button look shared by every dialog, list, menu and the file dialog |
| `Dialogs.*` | The in-window message, question, text-entry and list boxes, and popup menus (save prompts, rename, Theme..., right-click menus ...) |
| `FileChooser.*`, `ChooserLogic.*` | The open / save dialog; its path, sorting and filter logic (no GUI) |
| `FindBar.*`, `FindEngine.*` | Find / Replace bar inside the window; the search itself (plain, whole word, regex) |
| `Palette.*`, `ProjectIndex.*` | The palette overlay; folder file list and text search |
| `Encoding.*` | Detecting, decoding and encoding file encodings (no GUI, `tests/test_encoding.cxx`) |
| `UndoStack.*` | Per-tab multi-level undo/redo history (no GUI, `tests/test_undo.cxx`) |
| `SymbolPanel.*`, `Completion.*`, `CompletionPopup.h` | The sidebar Symbols section; the words auto-complete offers (no GUI, `tests/test_completion.cxx`); the list under the caret |
| `RecentFiles.*` | The desktop's recently-used list (`~/.local/share/recently-used.xbel`, shared with GTK editors and file dialogs; no GUI) |
| `OutputPane.*`, `RunLogic.*`, `ProcessRunner.*` | The Run panel; command placeholders, output cleaning and `file:line` parsing (no GUI); running a command without blocking (no GUI) |
| `Recovery.*` | Crash-recovery snapshots in `~/.flitpad_recovery` (toolkit independent) |
| `Fuzzy.*` | Fuzzy scoring and the symbol scanner (toolkit independent, `tests/test_fuzzy.cxx`) |
| `FlatLook.*`, `StatusBar.h`, `Splitter.h` | Flat boxes and slim scrollbar; status bar; sidebar drag handle |
| `CustomTabs.h`, `CodeEditor.h`, `TabData.h` | The flat tab bar; the editor widget with its overlays; per-tab state |
| `tests/` | `make test`; `tests/show_styles` prints highlighter output for a file |

## 📄 License

Distributed under the MIT License. See `LICENSE` for more information.
