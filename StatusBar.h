#ifndef STATUS_BAR_H
#define STATUS_BAR_H

#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>
#include <functional>
#include <string>
#include <vector>

#include "Theme.h"

// Bottom bar: a message / file path on the left, and clickable segments on the right
// (position, selection, encoding, line ending, language). The owner decides what a
// click on a segment does.
class StatusBar : public Fl_Widget {
public:
    enum { SEG_NONE = 0, SEG_POS, SEG_SEL, SEG_ENC, SEG_EOL, SEG_LANG };

    struct Segment {
        int id;
        std::string text;
        bool clickable;
    };

    std::function<void(int)> on_click;

    StatusBar(int x, int y, int w, int h) : Fl_Widget(x, y, w, h), hover_(-1) { box(FL_NO_BOX); }

    void set_left(const std::string& s) {
        if (s == left_) return;
        left_ = s;
        redraw();
    }

    void set_segments(const std::vector<Segment>& v) {
        bool same = v.size() == segs_.size();
        for (size_t i = 0; same && i < v.size(); ++i) same = v[i].id == segs_[i].id && v[i].text == segs_[i].text;
        if (same) return;
        segs_ = v;
        redraw();
    }

    int handle(int event) override {
        switch (event) {
            case FL_ENTER:
            case FL_MOVE: {
                const int i = segment_at(Fl::event_x());
                const bool ok = i >= 0 && segs_[static_cast<size_t>(i)].clickable;
                const int nh = ok ? i : -1;
                if (nh != hover_) { hover_ = nh; redraw(); }
                return 1;
            }
            case FL_LEAVE:
                if (hover_ != -1) { hover_ = -1; redraw(); }
                return 1;
            case FL_PUSH: {
                const int i = segment_at(Fl::event_x());
                if (i >= 0 && segs_[static_cast<size_t>(i)].clickable && on_click) {
                    const int id = segs_[static_cast<size_t>(i)].id;
                    on_click(id);
                }
                return 1;
            }
            default:
                return Fl_Widget::handle(event);
        }
    }

    void draw() override {
        const ColorSchemes::Scheme& sc = Theme::scheme();
        const unsigned panel = Theme::panel_hex();
        fl_color(Theme::rgb(panel));
        fl_rectf(x(), y(), w(), h());
        fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.14)));
        fl_rectf(x(), y(), w(), 1);

        fl_font(FL_HELVETICA, 12);
        const unsigned fg = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, 0.80), panel);
        const unsigned dim = ColorMath::ensure_contrast(ColorMath::blend(panel, sc.text, 0.62), panel);
        const int ty = y() + (h() + fl_height()) / 2 - fl_descent() + 1;

        // segments from the right edge inwards
        int rx = x() + w();
        rects_.assign(segs_.size(), std::pair<int, int>(0, 0));
        for (size_t k = segs_.size(); k-- > 0;) {
            const int tw = static_cast<int>(fl_width(segs_[k].text.c_str()));
            const int sw = tw + 2 * PAD;
            rx -= sw;
            rects_[k] = std::pair<int, int>(rx, sw);
            if (static_cast<int>(k) == hover_) {
                fl_color(Theme::rgb(ColorMath::blend(panel, sc.text, 0.12)));
                fl_rectf(rx, y() + 1, sw, h() - 1);
            }
            fl_color(Theme::rgb(static_cast<int>(k) == hover_ ? fg : (segs_[k].clickable ? fg : dim)));
            fl_draw(segs_[k].text.c_str(), rx + PAD, ty);
        }

        // left text, elided to what is left
        const int avail = rx - x() - 2 * PAD;
        if (avail > 20) {
            fl_push_clip(x(), y(), rx - x(), h());
            fl_color(Theme::rgb(dim));
            fl_draw(fit(left_, avail).c_str(), x() + PAD + 2, ty);
            fl_pop_clip();
        }
    }

private:
    enum { PAD = 10 };
    std::string left_;
    std::vector<Segment> segs_;
    std::vector<std::pair<int, int> > rects_;
    int hover_;

    int segment_at(int ex) const {
        for (size_t i = 0; i < rects_.size(); ++i)
            if (ex >= rects_[i].first && ex < rects_[i].first + rects_[i].second) return static_cast<int>(i);
        return -1;
    }

    // Long paths lose their start, so the file name stays visible.
    static std::string fit(const std::string& s, int max_w) {
        if (fl_width(s.c_str()) <= max_w) return s;
        std::string t = s;
        while (t.size() > 4 && fl_width(("..." + t).c_str()) > max_w) {
            t.erase(0, 1);
            while (!t.empty() && (static_cast<unsigned char>(t[0]) & 0xC0) == 0x80) t.erase(0, 1);
        }
        return "..." + t;
    }
};

#endif
