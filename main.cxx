#include <FL/Fl.H>
#include <FL/filename.H>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <cerrno>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
#else
#include <windows.h>
#endif

#include "TextEditorApp.h"
#include "NativeTheme.h"
#include "FlatLook.h"

// Single-instance guard. The lock is held by the OS for as long as this process
// lives, so a lock left behind by a crash or reboot can never block a new start
// (a bare PID in a file can: the PID may since belong to an unrelated process).
// Returns true if another FlitPad instance already holds the lock.
static bool another_instance_running(const std::string& lock_path) {
#ifndef _WIN32
    int fd = open(lock_path.c_str(), O_RDWR | O_CREAT, 0644);
    if (fd < 0) return false;                       // unwritable HOME: just run
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        bool busy = (errno == EWOULDBLOCK);
        close(fd);
        return busy;
    }
    // we own it: keep fd open for the life of the process, record our pid for humans
    if (ftruncate(fd, 0) == 0) {
        std::string pid = std::to_string((int)getpid()) + "\n";
        ssize_t w = write(fd, pid.c_str(), pid.size());
        (void)w;
    }
    return false;
#else
    (void)lock_path;
    CreateMutexA(NULL, FALSE, "Local\\FlitPadSingleInstance");   // released by Windows at exit
    return GetLastError() == ERROR_ALREADY_EXISTS;
#endif
}

std::string get_lock_file_path() {
    const char* home = getenv("HOME");
    if (!home) home = getenv("USERPROFILE");
    if (home) return std::string(home) + "/.flitpad_lock";
    return ".flitpad_lock";
}

std::string get_command_file_path() {
    const char* home = getenv("HOME");
    if (!home) home = getenv("USERPROFILE");
    if (home) return std::string(home) + "/.flitpad_commands";
    return ".flitpad_commands";
}

int main(int argc, char** argv) {
    std::string lock_path = get_lock_file_path();
    if (another_instance_running(lock_path)) {
        std::string cmd_path = get_command_file_path();
        std::ofstream cmd_out(cmd_path.c_str(), std::ios::app);
        for (int i = 1; i < argc; ++i) {
            if (argv[i][0] != '-') {
                char abs_p[1024];
                if (fl_filename_absolute(abs_p, sizeof(abs_p), argv[i])) {
                    cmd_out << abs_p << "\n";
                } else {
                    cmd_out << argv[i] << "\n";
                }
            }
        }
        cmd_out.close();
        return 0;
    }

    Fl::scheme("gtk+");
    FlatLook::install();         // flat boxes over the gtk+ ones
    Fl::scrollbar_size(12);   // colours come from the colour scheme: see TextEditorApp::apply_theme()

    TextEditorApp window(1200, 800, "FlitPad");

    window.load_session();

    {   // FLTK's own options (-geometry, -display ...) only: it prints its usage text for a plain file name
        std::vector<char*> fltk_args(1, argv[0]);
        for (int i = 1; i < argc; ++i) if (argv[i][0] == '-' && argv[i][1]) fltk_args.push_back(argv[i]);
        window.show(static_cast<int>(fltk_args.size()), fltk_args.data());
    }
    NativeTheme::apply(&window);   // Windows: dark title bar if the system is set to dark mode

    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-') {
            std::string path = argv[i];
            window.open_file(path);

            if (i == 1) {
                std::string abs_path = path;
                if (path.rfind("file://", 0) == 0) {
                    abs_path = path.substr(7);
                    if (abs_path.rfind("localhost", 0) == 0) abs_path = abs_path.substr(9);
                }
                char full_p[1024];
                if (fl_filename_absolute(full_p, sizeof(full_p), abs_path.c_str())) {
                    abs_path = full_p;
                }
                std::replace(abs_path.begin(), abs_path.end(), '\\', '/');
                size_t last_slash = abs_path.find_last_of('/');
                if (last_slash != std::string::npos) {
                    std::string dir = abs_path.substr(0, last_slash);
                    window.set_current_dir(dir);
                }
            }
        }
    }

    if (window.open_tabs_.empty()) window.new_file();   // never start with an empty gray window

    return Fl::run();
}