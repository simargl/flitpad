#include "ProcessRunner.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifdef _WIN32

struct ProcessRunner::Impl {
    HANDLE process = nullptr, thread = nullptr, pipe = nullptr, job = nullptr;
};

ProcessRunner::ProcessRunner() : state_(IDLE), exit_code_(0), stopped_(false), impl_(new Impl()) {}
ProcessRunner::~ProcessRunner() { stop(); delete impl_; }

bool ProcessRunner::start(const std::string& command, const std::string& folder, std::string& error) {
    stop();
    stopped_ = false;
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;
    HANDLE read_end = nullptr, write_end = nullptr;
    if (!CreatePipe(&read_end, &write_end, &sa, 0)) { error = "Could not create a pipe"; return false; }
    SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = write_end;
    si.hStdError = write_end;
    si.hStdInput = INVALID_HANDLE_VALUE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    std::string line = "cmd.exe /C \"" + command + "\"";
    std::string buffer = line;   // CreateProcess may modify the string
    buffer.push_back('\0');
    const BOOL ok = CreateProcessA(nullptr, &buffer[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                                   folder.empty() ? nullptr : folder.c_str(), &si, &pi);
    CloseHandle(write_end);
    if (!ok) { CloseHandle(read_end); error = "Could not start: " + command; return false; }

    impl_->job = CreateJobObjectA(nullptr, nullptr);
    if (impl_->job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info;
        ZeroMemory(&info, sizeof(info));
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(impl_->job, JobObjectExtendedLimitInformation, &info, sizeof(info));
        AssignProcessToJobObject(impl_->job, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    impl_->process = pi.hProcess;
    impl_->thread = pi.hThread;
    impl_->pipe = read_end;
    state_ = RUNNING;
    return true;
}

bool ProcessRunner::poll(std::string& out) {
    if (state_ != RUNNING) return false;
    char buf[8192];
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(impl_->pipe, nullptr, 0, nullptr, &avail, nullptr)) break;   // pipe closed
        if (avail == 0) break;
        DWORD got = 0;
        if (!ReadFile(impl_->pipe, buf, sizeof(buf), &got, nullptr) || got == 0) break;
        out.append(buf, got);
    }
    if (WaitForSingleObject(impl_->process, 0) == WAIT_OBJECT_0) {
        DWORD avail = 0;
        while (PeekNamedPipe(impl_->pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {   // final output
            DWORD got = 0;
            if (!ReadFile(impl_->pipe, buf, sizeof(buf), &got, nullptr) || got == 0) break;
            out.append(buf, got);
        }
        DWORD code = 0;
        GetExitCodeProcess(impl_->process, &code);
        exit_code_ = static_cast<int>(code);
        finish_();
        return false;
    }
    return true;
}

void ProcessRunner::finish_() {
    if (impl_->pipe) CloseHandle(impl_->pipe);
    if (impl_->thread) CloseHandle(impl_->thread);
    if (impl_->process) CloseHandle(impl_->process);
    if (impl_->job) CloseHandle(impl_->job);
    impl_->pipe = impl_->thread = impl_->process = impl_->job = nullptr;
    state_ = DONE;
}

void ProcessRunner::stop() {
    if (state_ != RUNNING) return;
    stopped_ = true;
    if (impl_->job) TerminateJobObject(impl_->job, 1);
    else if (impl_->process) TerminateProcess(impl_->process, 1);
    if (impl_->process) WaitForSingleObject(impl_->process, 2000);
    exit_code_ = -1;
    finish_();
}

#else   // POSIX

struct ProcessRunner::Impl {
    pid_t pid = -1;
    int fd = -1;
};

ProcessRunner::ProcessRunner() : state_(IDLE), exit_code_(0), stopped_(false), impl_(new Impl()) {}
ProcessRunner::~ProcessRunner() { stop(); delete impl_; }

bool ProcessRunner::start(const std::string& command, const std::string& folder, std::string& error) {
    stop();
    stopped_ = false;
    int fds[2];
    if (pipe(fds) != 0) { error = "Could not create a pipe"; return false; }
    // Report a failed exec / chdir through a second pipe that closes on exec.
    int status_fds[2];
    if (pipe(status_fds) != 0) { close(fds[0]); close(fds[1]); error = "Could not create a pipe"; return false; }
    fcntl(status_fds[1], F_SETFD, FD_CLOEXEC);

    const pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]); close(fds[1]); close(status_fds[0]); close(status_fds[1]);
        error = "Could not start a process";
        return false;
    }
    if (pid == 0) {
        setpgid(0, 0);   // own process group, so stop() can end everything it starts
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        const int null_in = open("/dev/null", O_RDONLY);
        if (null_in >= 0) { dup2(null_in, 0); if (null_in > 2) close(null_in); }
        close(fds[0]);
        if (fds[1] > 2) close(fds[1]);
        close(status_fds[0]);
        if (!folder.empty() && chdir(folder.c_str()) != 0) {
            const int e = errno;
            if (write(status_fds[1], &e, sizeof(e)) < 0) {}
            _exit(127);
        }
        signal(SIGPIPE, SIG_DFL);
        execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
        const int e = errno;
        if (write(status_fds[1], &e, sizeof(e)) < 0) {}
        _exit(127);
    }
    setpgid(pid, pid);   // also from the parent: whichever runs first wins, no race
    close(fds[1]);
    close(status_fds[1]);
    int child_errno = 0;
    const ssize_t n = read(status_fds[0], &child_errno, sizeof(child_errno));
    close(status_fds[0]);
    if (n == static_cast<ssize_t>(sizeof(child_errno))) {
        close(fds[0]);
        int st = 0;
        waitpid(pid, &st, 0);
        error = "Could not run the command in " + folder;
        return false;
    }
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL, 0) | O_NONBLOCK);
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    impl_->pid = pid;
    impl_->fd = fds[0];
    state_ = RUNNING;
    return true;
}

bool ProcessRunner::poll(std::string& out) {
    if (state_ != RUNNING) return false;
    char buf[8192];
    bool eof = false;
    for (;;) {   // read what is there; stop at "nothing more right now"
        const ssize_t n = read(impl_->fd, buf, sizeof(buf));
        if (n > 0) { out.append(buf, static_cast<size_t>(n)); continue; }
        if (n == 0) eof = true;
        else if (errno == EINTR) continue;
        break;
    }
    int status = 0;
    const pid_t r = waitpid(impl_->pid, &status, WNOHANG);
    if (r == impl_->pid) {
        // Exited. Take whatever it wrote last; a background child that still holds the pipe must not keep us here.
        for (;;) {
            const ssize_t n = read(impl_->fd, buf, sizeof(buf));
            if (n > 0) { out.append(buf, static_cast<size_t>(n)); continue; }
            if (n < 0 && errno == EINTR) continue;
            break;
        }
        exit_code_ = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        impl_->pid = -1;
        finish_();
        return false;
    }
    (void)eof;
    return true;
}

void ProcessRunner::finish_() {
    if (impl_->fd >= 0) close(impl_->fd);
    impl_->fd = -1;
    state_ = DONE;
}

void ProcessRunner::stop() {
    if (state_ != RUNNING) return;
    stopped_ = true;
    if (impl_->pid > 0) {
        kill(-impl_->pid, SIGKILL);   // the whole group
        kill(impl_->pid, SIGKILL);
        int status = 0;
        waitpid(impl_->pid, &status, 0);
        impl_->pid = -1;
    }
    exit_code_ = -1;
    finish_();
}

#endif
