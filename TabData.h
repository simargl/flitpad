#ifndef TAB_DATA_H
#define TAB_DATA_H

#include <FL/Fl_Group.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Tabs.H>
#include <string>

#include "UndoStack.h"

struct TabData {
    Fl_Group* group;
    Fl_Text_Editor* editor;
    Fl_Text_Buffer* buffer;
    Fl_Text_Buffer* style_buffer;
    std::string filepath;
    std::string filename;
    std::string language;     // cached Highlighter::detect_language() result
    bool is_modified;
    bool is_untitled;         // created with Ctrl+N and never saved: Save asks for a name
    std::string encoding = "UTF-8";   // what the file holds on disk (the buffer is always UTF-8): see Encoding.h
    bool crlf;                // file used CRLF line endings; preserved on save
    bool restyle_pending;     // a debounced re-highlight is scheduled
    bool wrapped = false;     // word wrap is on (configure_editor decides: prose wraps by default)
    int wrap_override = 0;    // 0 = by language, 1 = always wrap, 2 = never wrap (Toggle Word Wrap)
    long long mtime;          // file modification time when we last read or wrote it
    Fl_Tabs* tabs;
    bool recovery_dirty = false;   // changed since the last crash-recovery snapshot
    bool has_snapshot = false;     // a recovery snapshot of this tab exists on disk
    std::string snapshot_path;     // the path that snapshot was stored under
    UndoStack undo;                // this file's undo/redo steps (FLTK's own undo is single-step and shared)
    bool undoing = false;          // an undo/redo is being applied: do not record it as an edit

    TabData()
        : group(0), editor(0), buffer(0), style_buffer(0), language("Plain Text"),
          is_modified(false), is_untitled(false), crlf(false), restyle_pending(false), mtime(0), tabs(0) {}
};

#endif
