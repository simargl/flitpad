#ifndef PROCESS_RUNNER_H
#define PROCESS_RUNNER_H

// Runs one shell command in a folder and hands back its output (stdout and stderr
// together) without blocking: poll() is called from a timer. No FLTK.
//   POSIX:   /bin/sh -c "command", in its own process group (stop() ends the whole tree)
//   Windows: cmd.exe /C "command", in a job object (stop() ends the whole tree)

#include <string>

class ProcessRunner {
public:
    ProcessRunner();
    ~ProcessRunner();    // stops a command that is still running

    bool start(const std::string& command, const std::string& folder, std::string& error);

    // Appends the output that is available now to `out`. Returns true while there may be more
    // (the command runs, or output is left), false once it ended and everything was read.
    bool poll(std::string& out);

    bool running() const { return state_ == RUNNING; }
    bool finished() const { return state_ == DONE; }
    int exit_code() const { return exit_code_; }     // valid when finished(); -1 if it was stopped or killed by a signal
    bool was_stopped() const { return stopped_; }

    // Ends the command and everything it started; returns when it is gone.
    void stop();

private:
    enum State { IDLE, RUNNING, DONE };
    State state_;
    int exit_code_;
    bool stopped_;
    struct Impl;
    Impl* impl_;
    void finish_();
    ProcessRunner(const ProcessRunner&);
    ProcessRunner& operator=(const ProcessRunner&);
};

#endif
