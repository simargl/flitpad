CXX      ?= g++
# Lean by default: -O2, unused code dropped at link time, symbols stripped.
# `make SMALL=0` keeps symbols for debugging; `make LTO=1` shrinks
# it a few percent more (link-time optimisation, slower to build).
SMALL ?= 1
ifeq ($(SMALL),1)
CXXFLAGS ?= -O2 -ffunction-sections -fdata-sections
ifeq ($(shell uname -s),Darwin)
LINK_SMALL = -Wl,-dead_strip -Wl,-x
else
LINK_SMALL = -Wl,--gc-sections -s
endif
else
CXXFLAGS ?= -O2
endif
ifeq ($(LTO),1)
CXXFLAGS += -flto
LINK_SMALL += -flto $(CXXFLAGS)
endif
PREFIX   ?= /usr/local

# -MMD/-MP: header changes trigger the right rebuilds
ALL_CXXFLAGS = -std=c++11 -Wall -Wextra -MMD -MP $(CXXFLAGS) $(shell fltk-config --cxxflags)
LDFLAGS_FLTK = $(shell fltk-config --use-images --ldflags)

# MinGW (MSYS2) produces flitpad.exe
ifeq ($(OS),Windows_NT)
EXEEXT = .exe
endif
TARGET = flitpad$(EXEEXT)
SRCS   = main.cxx TextEditorApp.cxx FindEngine.cxx FindBar.cxx Highlighter.cxx EditHelpers.cxx PathUtil.cxx Settings.cxx IconFont.cxx ColorSchemes.cxx SessionFile.cxx TextFile.cxx NativeTheme.cxx FlatLook.cxx Fuzzy.cxx ProjectIndex.cxx Palette.cxx ChooserLogic.cxx FileChooser.cxx FontPick.cxx Recovery.cxx RunLogic.cxx ProcessRunner.cxx OutputPane.cxx Dialogs.cxx DialogStyle.cxx RecentFiles.cxx SymbolPanel.cxx Completion.cxx UndoStack.cxx Encoding.cxx
OBJS   = $(SRCS:.cxx=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS_FLTK) $(LINK_SMALL)

%.o: %.cxx
	$(CXX) $(ALL_CXXFLAGS) -c $< -o $@

# Highlighter and EditHelpers don't depend on FLTK, so the tests build without it.
test: tests/test_highlight tests/test_paths tests/test_settings tests/test_schemes tests/test_session tests/test_textfile tests/test_fuzzy tests/test_find tests/test_chooser tests/test_fontpick tests/test_projectindex tests/test_recovery tests/test_run tests/test_recent tests/test_completion tests/test_undo tests/test_edit tests/test_encoding
	./tests/test_highlight
	./tests/test_paths
	./tests/test_settings
	./tests/test_schemes
	./tests/test_session
	./tests/test_textfile
	./tests/test_fuzzy
	./tests/test_find
	./tests/test_chooser
	./tests/test_fontpick
	./tests/test_projectindex
	./tests/test_recovery
	./tests/test_run
	./tests/test_recent
	./tests/test_completion
	./tests/test_undo
	./tests/test_edit
	./tests/test_encoding

tests/test_highlight: tests/test_highlight.cxx Highlighter.cxx EditHelpers.cxx Highlighter.h EditHelpers.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_highlight.cxx Highlighter.cxx EditHelpers.cxx -o $@

tests/test_paths: tests/test_paths.cxx PathUtil.cxx PathUtil.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_paths.cxx PathUtil.cxx -o $@

tests/test_settings: tests/test_settings.cxx Settings.cxx IconFont.cxx Settings.h IconFont.h ColorMath.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_settings.cxx Settings.cxx IconFont.cxx -o $@

tests/test_schemes: tests/test_schemes.cxx ColorSchemes.cxx Highlighter.cxx ColorSchemes.h ColorMath.h Highlighter.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_schemes.cxx ColorSchemes.cxx Highlighter.cxx -o $@

tests/test_session: tests/test_session.cxx SessionFile.cxx Settings.cxx SessionFile.h Settings.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_session.cxx SessionFile.cxx Settings.cxx -o $@

tests/test_textfile: tests/test_textfile.cxx TextFile.cxx PathUtil.cxx Encoding.cxx TextFile.h PathUtil.h Encoding.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_textfile.cxx TextFile.cxx PathUtil.cxx Encoding.cxx -o $@

tests/test_encoding: tests/test_encoding.cxx Encoding.cxx TextFile.cxx Encoding.h TextFile.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_encoding.cxx Encoding.cxx TextFile.cxx -o $@

tests/test_recovery: tests/test_recovery.cxx Recovery.cxx Recovery.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_recovery.cxx Recovery.cxx -o $@

tests/test_run: tests/test_run.cxx RunLogic.cxx ProcessRunner.cxx RunLogic.h ProcessRunner.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_run.cxx RunLogic.cxx ProcessRunner.cxx -pthread -o $@

tests/test_recent: tests/test_recent.cxx RecentFiles.cxx RecentFiles.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_recent.cxx RecentFiles.cxx -o $@

tests/test_completion: tests/test_completion.cxx Completion.cxx Completion.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_completion.cxx Completion.cxx -o $@

tests/test_edit: tests/test_edit.cxx EditHelpers.cxx Highlighter.cxx EditHelpers.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_edit.cxx EditHelpers.cxx Highlighter.cxx -o $@

tests/test_undo: tests/test_undo.cxx UndoStack.cxx UndoStack.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_undo.cxx UndoStack.cxx -o $@

tests/test_fuzzy: tests/test_fuzzy.cxx Fuzzy.cxx Fuzzy.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_fuzzy.cxx Fuzzy.cxx -o $@

tests/test_find: tests/test_find.cxx FindEngine.cxx FindEngine.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_find.cxx FindEngine.cxx -o $@

tests/test_chooser: tests/test_chooser.cxx ChooserLogic.cxx ChooserLogic.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_chooser.cxx ChooserLogic.cxx -o $@

tests/test_fontpick: tests/test_fontpick.cxx FontPick.cxx FontPick.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/test_fontpick.cxx FontPick.cxx -o $@

tests/test_projectindex: tests/test_projectindex.cxx ProjectIndex.cxx ProjectIndex.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) $(shell fltk-config --cxxflags) tests/test_projectindex.cxx ProjectIndex.cxx -o $@ $(LDFLAGS_FLTK)

# ./tests/show_styles <Language> <file> [--runs]  -- prints the highlighter's output
tests/show_styles: tests/show_styles.cxx Highlighter.cxx Highlighter.h
	$(CXX) -std=c++11 -Wall -Wextra $(CXXFLAGS) tests/show_styles.cxx Highlighter.cxx -o $@

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	install -Dm644 flitpad.png $(DESTDIR)$(PREFIX)/share/icons/hicolor/64x64/apps/flitpad.png

clean:
	rm -f $(OBJS) $(OBJS:.o=.d) $(TARGET) tests/test_highlight tests/test_paths tests/test_settings tests/test_schemes tests/test_session tests/test_textfile tests/test_fuzzy tests/test_find tests/test_chooser tests/test_fontpick tests/test_projectindex tests/test_recovery tests/test_run tests/test_recent tests/test_completion tests/test_undo tests/test_edit tests/test_encoding tests/show_styles

appimage: all
	rm -rf AppDir
	mkdir -p AppDir/usr/bin AppDir/usr/share/applications AppDir/usr/share/icons/hicolor/64x64/apps
	cp flitpad AppDir/usr/bin/
	cp flitpad.png AppDir/usr/share/icons/hicolor/64x64/apps/flitpad.png
	cp flitpad.png AppDir/flitpad.png

	echo '#!/bin/sh' > AppDir/AppRun
	echo 'SELF="$$(readlink -f "$$0")"' >> AppDir/AppRun
	echo 'HERE="$$(dirname "$$SELF")"' >> AppDir/AppRun
	echo 'exec "$$HERE/usr/bin/flitpad" "$$@"' >> AppDir/AppRun
	chmod +x AppDir/AppRun

	echo "[Desktop Entry]" > AppDir/usr/share/applications/flitpad.desktop
	echo "Name=Flitpad" >> AppDir/usr/share/applications/flitpad.desktop
	echo "Exec=flitpad" >> AppDir/usr/share/applications/flitpad.desktop
	echo "Icon=flitpad" >> AppDir/usr/share/applications/flitpad.desktop
	echo "Type=Application" >> AppDir/usr/share/applications/flitpad.desktop
	echo "Categories=Utility;TextEditor;" >> AppDir/usr/share/applications/flitpad.desktop
	ln -sf usr/share/applications/flitpad.desktop AppDir/flitpad.desktop

	wget -nc https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage
	chmod +x appimagetool-x86_64.AppImage

	# Extract appimagetool to bypass FUSE requirements inside Docker
	./appimagetool-x86_64.AppImage --appimage-extract

	# Run the extracted tool
	ARCH=x86_64 ./squashfs-root/AppRun AppDir FLitpad-x86_64.AppImage

-include $(OBJS:.o=.d)

.PHONY: all clean test install appimage
