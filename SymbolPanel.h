// SymbolPanel.h - the "Symbols" section at the bottom of the sidebar: the functions, classes and
// headings of the current file (Fuzzy::find_symbols). Click a row to jump there; the row of the symbol
// the caret is in stays selected. A header strip with a chevron collapses it.
#ifndef SYMBOL_PANEL_H
#define SYMBOL_PANEL_H

#include <FL/Fl_Browser.H>
#include <FL/Fl_Group.H>
#include <functional>
#include <string>
#include <vector>

#include "Fuzzy.h"

class SymbolBrowser;

class SymbolPanel : public Fl_Group {
public:
    static const int HEADER_H = 30;

    std::function<void(int)> on_pick;      // 1-based line of the clicked symbol
    std::function<void()> on_toggle;       // collapsed or expanded: the owner re-lays out the sidebar

    SymbolPanel(int x, int y, int w, int h);

    void set_symbols(const std::vector<Fuzzy::Symbol>& symbols);
    size_t count() const { return symbols_.size(); }
    void set_current_line(int line0);

    bool collapsed() const { return collapsed_; }
    void set_collapsed(bool c);
    void apply_theme();

    void place(int x, int y, int w, int h);   // resize; the list gets what is left under the header
    int handle(int event) override;

protected:
    void draw() override;

private:
    friend class SymbolBrowser;
    std::vector<Fuzzy::Symbol> symbols_;
    SymbolBrowser* list_;
    bool collapsed_ = false;
    bool hover_header_ = false;
    int current_ = -1;

    void layout_list();
    static void list_cb(Fl_Widget*, void* data);
};

#endif
