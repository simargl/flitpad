#ifndef CODE_EDITOR_H
#define CODE_EDITOR_H

#include <FL/Fl.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>

#include "FindEngine.h"
#include "FlatLook.h"
#include "Theme.h"

// Fl_Text_Editor that exposes what FLTK 1.3 keeps protected, with a more modern look:
//  * slim scrollbars (FlatLook::SlimScrollbar)
//  * current-line marker, matching-bracket outline and indent guides, drawn over the
//    text after the base class has painted it (so they never hide anything)
//  * Ctrl+mouse wheel asks the owner to zoom
class CodeEditor : public Fl_Text_Editor {
public:
    bool guides = true;          // vertical indent guides
    bool line_marker = true;     // the current line: hairlines above and below + an accent bar
    bool bracket_match = true;   // outline the bracket next to the caret and its partner

    CodeEditor(int x, int y, int w, int h, const char* l = 0) : Fl_Text_Editor(x, y, w, h, l) {
        // Replace the stock scrollbars (same callbacks) with the slim ones.
        delete mVScrollBar;
        delete mHScrollBar;
        begin();
        mVScrollBar = new FlatLook::SlimScrollbar(0, 0, 1, 1);
        mVScrollBar->callback(reinterpret_cast<Fl_Callback*>(v_scrollbar_cb), this);
        mHScrollBar = new FlatLook::SlimScrollbar(0, 0, 1, 1);
        mHScrollBar->type(FL_HORIZONTAL);
        mHScrollBar->callback(reinterpret_cast<Fl_Callback*>(h_scrollbar_cb), this);
        end();
        scrollbar_width(12);
        resize(x, y, w, h);
    }

    // Buffer position nearest to the window coordinates (x, y), as the caret would
    // be placed by a click. xy_to_position() is protected in Fl_Text_Display.
    // FLTK's xy_to_position() only moves on to the next character once the pointer has passed the
    // whole of the letter under it (measured with 1.3.8: CURSOR_POS does not round), so a drag had to
    // cover a letter completely before it was selected. This rounds to the nearest boundary instead.
    int position_at(int x, int y) const {
        int p = xy_to_position(x, y, CHARACTER_POS);
        const Fl_Text_Buffer* b = buffer();
        if (!b || p >= b->length() || b->byte_at(p) == '\n') return p;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        const int q = b->next_char(p);
        if (position_to_xy(p, &x0, &y0) && position_to_xy(q, &x1, &y1) && y1 == y0 && x >= (x0 + x1) / 2) return q;
        return p;
    }

    // Matches of the find bar, sorted; outlined in the text and ticked on the scrollbar.
    // Owned by the find bar (null: nothing to show).
    const std::vector<FindEngine::Match>* find_matches = nullptr;

    // Scroll so that `pos` is visible, roughly in the middle when it was off screen.
    void center_on(int pos) {
        int x = 0, y = 0;
        if (!position_to_xy(pos, &x, &y) && !mContinuousWrap && buffer()) {
            const int line = buffer()->count_lines(0, pos) + 1;
            scroll(std::max(1, line - mNVisibleLines / 2), mHorizOffset);
        }
        show_insert_position();
    }

    // Called with the text of a *drop*; returns true if it was a list of files and has
    // been handled (the text is then not inserted). Ordinary Ctrl+V pastes never go here.
    std::function<bool(const std::string&)> on_drop;

    // Ctrl+wheel: +1 / -1 per notch (up = +1).
    std::function<void(int)> on_zoom;

    // After a key press or mouse action in the editor (the caret may have moved).
    std::function<void()> on_caret;

    // Before the editor sees a key: return true to take it (the completion list uses Up/Down/Tab/Enter/Esc).
    std::function<bool()> key_filter;

    // Redraw if the caret moved to another line or next to another bracket. The owner
    // calls this whenever the caret may have moved (the status bar refresh does).
    void refresh_overlays() {
        const State now = state();
        if (!(now == last_)) redraw();
    }

    int handle(int event) override {
        // FLTK delivers a drop as FL_DND_RELEASE followed by FL_PASTE with the data, so
        // remember the release to tell a drop from a clipboard paste. (FL_DND_LEAVE is not
        // used to reset it: some FLTK versions send one between the two.)
        switch (event) {
            case FL_KEYBOARD:
                if (key_filter && key_filter()) return 1;
                dropping_ = false;
                break;
            case FL_DND_ENTER:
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
            case FL_MOUSEWHEEL:
                if ((Fl::event_state() & FL_CTRL) && on_zoom && Fl::event_dy() != 0) {
                    on_zoom(Fl::event_dy() < 0 ? 1 : -1);
                    return 1;
                }
                break;
            default:
                break;
        }
        const int ret = Fl_Text_Editor::handle(event);
        // Fl_Text_Display places the caret and the drag end with the swapped position type (see
        // position_at); redo that part with the right one. Word / line drags and drag-and-drop keep FLTK's.
        if ((event == FL_PUSH || event == FL_DRAG) && Fl::event_button() == FL_LEFT_MOUSE && dragging && dragType == DRAG_CHAR &&
            buffer()) {
            const int p = position_at(Fl::event_x(), Fl::event_y());
            if (event == FL_PUSH) {
                if (!(Fl::event_state() & FL_SHIFT) && Fl::event_clicks() == 0) {
                    dragPos = p;
                    buffer()->unselect();
                    insert_position(p);
                }
            } else {
                if (p != dragPos) buffer()->select(std::min(dragPos, p), std::max(dragPos, p));
                else buffer()->unselect();
                insert_position(p);
            }
        }
        if (event == FL_KEYBOARD || event == FL_PUSH || event == FL_DRAG || event == FL_RELEASE) {
            refresh_overlays();
            if (on_caret) on_caret();
        }
        return ret;
    }

    // Position of the bracket matching the one next to the caret (the one before it wins), or -1.
    int matching_bracket() const {
        const Fl_Text_Buffer* buf = buffer();
        if (!buf) return -1;
        const int pos = insert_position();
        char partner = 0;
        bool opening = false;
        int p = -1;
        if (pos > 0 && bracket_kind(buf->byte_at(pos - 1), partner, opening)) p = pos - 1;
        else if (pos < buf->length() && bracket_kind(buf->byte_at(pos), partner, opening)) p = pos;
        if (p < 0) return -1;
        int a, b;
        find_bracket_pair(pos, a, b);
        if (a < 0) return -1;
        return p == a ? b : a;
    }

protected:
    void draw() override {
        Fl_Text_Editor::draw();
        if (!buffer()) return;
        draw_gutter();
        fl_push_clip(text_area.x, text_area.y, text_area.w, text_area.h);
        draw_overlays();
        fl_pop_clip();
        draw_find_ticks();
        last_ = state();
    }

private:
    struct State {
        int caret_line_start, bracket_a, bracket_b;
        bool operator==(const State& o) const {
            return caret_line_start == o.caret_line_start && bracket_a == o.bracket_a && bracket_b == o.bracket_b;
        }
    };

    bool dropping_ = false;
    State last_ = {-2, -2, -2};

    State state() const {
        State s = {0, -1, -1};
        if (!buffer()) return s;
        const int pos = insert_position();
        s.caret_line_start = buffer()->line_start(pos);
        if (bracket_match) find_bracket_pair(pos, s.bracket_a, s.bracket_b);
        return s;
    }

    static bool bracket_kind(char c, char& partner, bool& opening) {
        switch (c) {
            case '(': partner = ')'; opening = true;  return true;
            case '[': partner = ']'; opening = true;  return true;
            case '{': partner = '}'; opening = true;  return true;
            case ')': partner = '('; opening = false; return true;
            case ']': partner = '['; opening = false; return true;
            case '}': partner = '{'; opening = false; return true;
            default: return false;
        }
    }

    // The bracket just before the caret wins over the one just after it.
    void find_bracket_pair(int pos, int& a, int& b) const {
        a = b = -1;
        const Fl_Text_Buffer* buf = buffer();
        const int len = buf->length();
        char partner = 0;
        bool opening = false;
        int p = -1;
        if (pos > 0 && bracket_kind(buf->byte_at(pos - 1), partner, opening)) p = pos - 1;
        else if (pos < len && bracket_kind(buf->byte_at(pos), partner, opening)) p = pos;
        if (p < 0) return;
        const char self = buf->byte_at(p);
        int depth = 0;
        const int limit = 20000;
        if (opening) {
            for (int i = p, n = 0; i < len && n < limit; ++i, ++n) {
                const char c = buf->byte_at(i);
                if (c == self) ++depth;
                else if (c == partner && --depth == 0) { a = p; b = i; return; }
            }
        } else {
            for (int i = p, n = 0; i >= 0 && n < limit; --i, ++n) {
                const char c = buf->byte_at(i);
                if (c == self) ++depth;
                else if (c == partner && --depth == 0) { a = i; b = p; return; }
            }
        }
    }

    // FLTK 1.3 paints the line-number column in a colour of its own (linenumber_bgcolor() is
    // ignored), so the column is painted again here: same background as the editor with a
    // faint tint, quiet numbers, and the caret's line number in the text colour.
    void draw_gutter() {
        const int gw = linenumber_width();
        const int line_h = mMaxsize;
        if (gw <= 0 || line_h <= 0) return;
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const int gx = x() + Fl::box_dx(box());
        const int bottom = y() + h() - Fl::box_dy(box()) - (mHScrollBar && mHScrollBar->visible() ? mHScrollBar->h() : 0);
        fl_push_clip(gx, y(), gw, bottom - y());
        fl_color(Theme::line_number_bg());
        fl_rectf(gx, y(), gw, bottom - y());
        fl_color(Theme::rgb(ColorMath::blend(sc.bg, sc.text, 0.07)));
        fl_rectf(gx + gw - 1, y(), 1, bottom - y());

        int caret_ls = buffer()->line_start(insert_position());
        int n = get_absolute_top_line_number();
        fl_font(linenumber_font(), linenumber_size());
        const Fl_Color dim = Theme::line_number_fg();
        const Fl_Color bright = Theme::rgb(ColorMath::blend(sc.bg, sc.text, 0.80));
        for (int v = 0; v < mNVisibleLines; ++v) {
            const int ls = mLineStarts[v];
            if (ls < 0) break;
            const bool starts = (ls == 0 || buffer()->byte_at(ls - 1) == '\n');
            if (v > 0 && starts) ++n;
            if (!starts) continue;
            char num[16];
            const int len = std::snprintf(num, sizeof(num), "%d", n);
            const int y0 = text_area.y + v * line_h;
            if (ls == caret_ls && line_marker) {
                fl_color(Theme::rgb(sc.cursor));
                fl_rectf(gx, y0, 2, line_h);
            }
            fl_color(ls == caret_ls ? bright : dim);
            fl_draw(num, len, gx + gw - 10 - static_cast<int>(fl_width(num, len)), y0 + (line_h + fl_height()) / 2 - fl_descent());
        }
        fl_pop_clip();
    }

    static Fl_Color find_color() { return Theme::rgb(0xFF9F1A); }

    // Draws buffer text [from, to) of one line at the window position of `from`, in the colours the
    // highlighter gave it, but on top of `fill` (the text colour is nudged until it can be read there).
    void draw_text_on(int from, int to, unsigned fill, bool force_dark) {
        const Fl_Text_Display::Style_Table_Entry* table = mStyleTable;
        for (int p = from; p < to;) {
            const int next = std::min(to, buffer()->next_char(p));
            int x = 0, y = 0;
            if (next <= p || !position_to_xy(p, &x, &y)) break;
            const char c = buffer()->byte_at(p);
            if (c != ' ' && c != '\t' && c != '\n') {
                Fl_Color col = textcolor();
                Fl_Font font = textfont();
                int size = textsize();
                if (mStyleBuffer && table) {
                    const int idx = mStyleBuffer->byte_at(p) - mUnfinishedStyle;
                    if (idx >= 0 && idx < mNStyles) { col = table[idx].color; font = table[idx].font; size = table[idx].size; }
                }
                unsigned rgb = 0;
                {
                    uchar r = 0, g = 0, b = 0;
                    Fl::get_color(col, r, g, b);
                    rgb = (static_cast<unsigned>(r) << 16) | (static_cast<unsigned>(g) << 8) | b;
                }
                rgb = force_dark ? 0x1B1B1B : ColorMath::ensure_contrast(rgb, fill, 140);
                fl_font(font, size);
                fl_color(Theme::rgb(rgb));
                const char* t = buffer()->text_range(p, next);
                if (t) {
                    fl_draw(t, next - p, x, y + mMaxsize - fl_descent());
                    free(const_cast<char*>(t));
                }
            }
            p = next;
        }
    }

    // Every match in view gets an amber background and the text is painted again on top of it, so
    // the result is easy to see and still readable. The current match (the selected one) is a
    // stronger orange with a frame; it replaces the plain grey selection.
    void draw_find_matches() {
        if (!find_matches || find_matches->empty() || mNVisibleLines <= 0 || mLineStarts[0] < 0) return;
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const int line_h = mMaxsize;
        int last_v = 0;
        for (int v = mNVisibleLines - 1; v >= 0; --v) if (mLineStarts[v] >= 0) { last_v = v; break; }
        const int vis_first = mLineStarts[0];
        const int vis_last = buffer()->line_end(mLineStarts[last_v]);
        const std::vector<FindEngine::Match>& m = *find_matches;
        size_t lo = 0, hi = m.size();
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (m[mid].end <= vis_first) lo = mid + 1; else hi = mid;
        }
        int sa = 0, sb = 0;
        const bool has_sel = buffer()->selection_position(&sa, &sb) != 0;
        // strong colours on purpose: a find result has to be seen at a glance, in dark and light schemes
        const unsigned other_fill = ColorMath::blend(sc.bg, 0xFFD02E, sc.dark ? 0.88 : 0.96);
        const unsigned other_edge = sc.dark ? 0xFFE27A : 0xC98A00;
        const unsigned cur_fill = 0xFF8A1F;
        const unsigned cur_edge = sc.dark ? 0xFFFFFF : 0x5A2400;
        const Fl_Font saved_font = fl_font();
        const Fl_Fontsize saved_size = fl_size();
        for (int pass = 0; pass < 2; ++pass) {          // others first, the current match on top
            for (size_t i = lo, n = 0; i < m.size() && m[i].start <= vis_last && n < 3000; ++i, ++n) {
                const bool cur = has_sel && sa == m[i].start && sb == m[i].end;
                if (cur != (pass == 1)) continue;
                int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
                if (!position_to_xy(m[i].start, &x1, &y1)) continue;
                int to = m[i].end;
                if (!position_to_xy(to, &x2, &y2) || y2 != y1) {      // runs on into the next row
                    to = std::min(to, buffer()->line_end(m[i].start));
                    x2 = text_area.x + text_area.w;
                    if (to > m[i].start) position_to_xy(to, &x2, &y2);
                }
                const int w = std::max(3, x2 - x1);
                const unsigned fill = cur ? cur_fill : other_fill;
                fl_color(Theme::rgb(fill));
                fl_rectf(x1, y1, w, line_h);
                draw_text_on(m[i].start, to, fill, cur);
                if (cur) {                                   // two-pixel frame around the current match
                    fl_color(Theme::rgb(cur_edge));
                    fl_rect(x1 - 1, y1 - 1, w + 2, line_h + 2);
                    fl_rect(x1, y1, w, line_h);
                } else {
                    fl_color(Theme::rgb(other_edge));
                    fl_rect(x1, y1, w, line_h);
                }
            }
        }
        fl_font(saved_font, saved_size);
    }

    // Small marks on the vertical scrollbar: where the matches are in the whole file.
    void draw_find_ticks() {
        if (!find_matches || find_matches->empty() || !mVScrollBar || !mVScrollBar->visible()) return;
        const int len = buffer()->length();
        if (len <= 0) return;
        const int top = mVScrollBar->y() + 2, span = std::max(1, mVScrollBar->h() - 6);
        fl_push_clip(mVScrollBar->x(), mVScrollBar->y(), mVScrollBar->w(), mVScrollBar->h());
        fl_color(find_color());
        int last_y = -10;
        for (size_t i = 0; i < find_matches->size(); ++i) {
            const int yy = top + static_cast<int>(static_cast<double>((*find_matches)[i].start) / len * span);
            if (yy - last_y < 4) continue;
            fl_rectf(mVScrollBar->x() + mVScrollBar->w() - 7, yy, 6, 3);
            last_y = yy;
        }
        fl_pop_clip();
    }

    void draw_overlays() {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const int line_h = mMaxsize;
        if (line_h <= 0) return;
        fl_font(textfont(), textsize());

        // ---- indent guides ----
        if (guides && !mContinuousWrap) {
            const int tabw = std::max(1, buffer()->tab_distance());
            const double space_w = fl_width(" ");
            const Fl_Color gc = Theme::rgb(ColorMath::blend(sc.bg, sc.text, 0.13));
            int carry = 0;                                           // blank lines continue the previous line's guides
            for (int v = 0; v < mNVisibleLines; ++v) {
                const int ls = mLineStarts[v];
                if (ls < 0) break;
                int col = 0, i = ls;
                bool blank = true;
                for (int n = 0; n < 200; ++n, ++i) {
                    const char c = buffer()->byte_at(i);
                    if (c == ' ') ++col;
                    else if (c == '\t') col += tabw - (col % tabw);
                    else { blank = (c == '\n' || c == '\0' || c == '\r'); break; }
                }
                const int indent = blank ? carry : col;
                if (!blank) carry = col;
                if (indent <= 0) continue;
                const int y0 = text_area.y + v * line_h;
                fl_color(gc);
                for (int c = 0; c < indent; c += tabw) {
                    const int gx = text_area.x - mHorizOffset + static_cast<int>(c * space_w + 0.5);
                    if (gx >= text_area.x && gx < text_area.x + text_area.w) fl_rectf(gx, y0, 1, line_h);
                }
            }
        }

        draw_find_matches();

        // ---- current line ----
        if (line_marker) {
            int cx = 0, cy = 0;
            if (position_to_xy(insert_position(), &cx, &cy)) {
                fl_color(Theme::rgb(ColorMath::blend(sc.bg, sc.text, 0.16)));
                fl_rectf(text_area.x, cy, text_area.w, 1);
                fl_rectf(text_area.x, cy + line_h - 1, text_area.w, 1);
            }
        }

        // ---- matching brackets ----
        const State st = state();
        if (st.bracket_a >= 0 && st.bracket_b >= 0) {
            const int ps[2] = {st.bracket_a, st.bracket_b};
            for (int k = 0; k < 2; ++k) {
                int bx = 0, by = 0;
                if (!position_to_xy(ps[k], &bx, &by)) continue;
                const char ch = buffer()->byte_at(ps[k]);
                const int bw = std::max(4, static_cast<int>(fl_width(&ch, 1)));
                fl_color(Theme::rgb(ColorMath::blend(sc.bg, sc.cursor, 0.85)));   // outline only: the glyph stays visible
                fl_rect(bx, by + 1, bw, line_h - 2);
            }
        }
    }
};

#endif
