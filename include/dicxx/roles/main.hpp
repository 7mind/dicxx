// The main function of a role application: the command line of the process, and SIGINT and SIGTERM
// as the request to stop.
//
// After Main of roles/launcher.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026
// Septimal Mind) at revision 742f5dd. This header needs POSIX: sigaction, pipe, read and write.
#pragma once

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <iostream>
#include <ostream>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <unistd.h>

#include "dicxx/roles/launcher.hpp"

namespace dicxx::roles {

namespace detail {

// The mutable state of the program that the launcher keeps, which is what a signal handler needs
// and nothing more. A handler receives the number of its signal and nothing else, so what it
// reports to has to be found in static storage, and atomic integers are what a handler may touch.
//
// signal_pipe is the descriptor to which the handler writes, or no_descriptor when nothing
// listens. handlers_running counts the handlers that are at work, so that the descriptor is not
// closed under one of them.
inline constexpr int no_descriptor = -1;
inline std::atomic<int> signal_pipe{no_descriptor};
inline std::atomic<int> handlers_running{0};

// The bytes that travel through the pipe.
inline constexpr char signal_arrived = 's';
inline constexpr char watch_ends = 'q';

// write_byte writes one byte to a descriptor, again if a signal interrupted the call.
inline void write_byte(int descriptor, char byte) {
    while (::write(descriptor, &byte, 1) < 0 && errno == EINTR) {
    }
}

// on_signal is the handler of SIGINT and SIGTERM. It does what a handler may do: it writes one
// byte to a pipe, and leaves the rest to the thread that reads the pipe.
inline void on_signal(int) {
    const int saved_errno = errno;
    handlers_running.fetch_add(1);
    if (const int descriptor = signal_pipe.load(); descriptor != no_descriptor) {
        write_byte(descriptor, signal_arrived);
    }
    handlers_running.fetch_sub(1);
    errno = saved_errno;
}

// SignalWatch turns SIGINT and SIGTERM into a request to stop, from start until it is destroyed.
// After the first signal the two signals have the effect again that they had before the watch, so
// a second one ends the process at once.
class SignalWatch {
  public:
    SignalWatch() = default;
    SignalWatch(const SignalWatch&) = delete;
    SignalWatch& operator=(const SignalWatch&) = delete;

    ~SignalWatch() {
        if (!reader_.joinable()) {
            return;
        }
        restore();
        write_byte(write_end_, watch_ends);
        reader_.join();
        close_pipe();
    }

    // start begins the watch, or tells why the signals of the process cannot be watched.
    std::expected<void, std::string> start() {
        int ends[2] = {no_descriptor, no_descriptor};
        if (::pipe(ends) != 0) {
            return std::unexpected(std::string("cannot open a pipe for the signals: ") + std::strerror(errno));
        }
        read_end_ = ends[0];
        write_end_ = ends[1];
        // a program that the application starts does not inherit the pipe
        ::fcntl(read_end_, F_SETFD, FD_CLOEXEC);
        ::fcntl(write_end_, F_SETFD, FD_CLOEXEC);
        signal_pipe.store(write_end_);

        struct sigaction action {};
        action.sa_handler = &on_signal;
        sigemptyset(&action.sa_mask);
        // a call that the signal interrupts is restarted, and the handler serves one signal
        action.sa_flags = SA_RESTART | SA_RESETHAND;
        if (::sigaction(SIGINT, &action, &previous_interrupt_) != 0) {
            const std::string reason = std::strerror(errno);
            close_pipe();
            return std::unexpected("cannot handle SIGINT: " + reason);
        }
        if (::sigaction(SIGTERM, &action, &previous_terminate_) != 0) {
            const std::string reason = std::strerror(errno);
            ::sigaction(SIGINT, &previous_interrupt_, nullptr);
            close_pipe();
            return std::unexpected("cannot handle SIGTERM: " + reason);
        }
        handling_.store(true);
        reader_ = std::thread([this] { read_signals(); });
        return {};
    }

    std::stop_token token() const noexcept { return source_.get_token(); }

  private:
    void read_signals() {
        for (;;) {
            char byte = 0;
            const ssize_t got = ::read(read_end_, &byte, 1);
            if (got < 0 && errno == EINTR) {
                continue;
            }
            if (got != 1 || byte == watch_ends) {
                return;
            }
            // from now on a signal has the effect that it had before the watch
            restore();
            source_.request_stop();
        }
    }

    // restore gives SIGINT and SIGTERM back the dispositions that they had; once.
    void restore() {
        if (handling_.exchange(false)) {
            ::sigaction(SIGINT, &previous_interrupt_, nullptr);
            ::sigaction(SIGTERM, &previous_terminate_, nullptr);
        }
    }

    // close_pipe closes the pipe when no handler writes to it any more: a handler that began
    // before the descriptor was withdrawn is waited for, one that begins later finds none.
    void close_pipe() {
        signal_pipe.store(no_descriptor);
        while (handlers_running.load() != 0) {
            std::this_thread::yield();
        }
        ::close(read_end_);
        ::close(write_end_);
    }

    int read_end_ = no_descriptor;
    int write_end_ = no_descriptor;
    struct sigaction previous_interrupt_ {};
    struct sigaction previous_terminate_ {};
    std::atomic<bool> handling_{false};
    std::stop_source source_;
    std::thread reader_;
};

// shows_colors tells whether the standard output is a terminal that shows colors.
inline bool shows_colors() {
    const char* no_color = std::getenv("NO_COLOR");
    const char* terminal = std::getenv("TERM");
    if ((no_color != nullptr && no_color[0] != '\0') || (terminal != nullptr && std::string_view(terminal) == "dumb")) {
        return false;
    }
    return ::isatty(STDOUT_FILENO) == 1;
}

}  // namespace detail

// main is the main function of a role application: it launches the roles named on the command
// line of the process and returns the exit status.
//
//     int main(int argc, char** argv) { return dicxx::roles::main(shop(), argc, argv); }
//
// SIGINT and SIGTERM ask the application to stop, see App::run; a second signal has the effect it
// has without the launcher, which ends the process at once. The status is 0, or 1 after the error
// was printed to the log. The signals of a process are one resource: a process runs one main at a
// time, where App::run may be called from several threads at once.
//
// The form with streams prints what the roles print to `out` and logs to `log`; the other form
// uses the standard output and the standard error.
inline int main(const App& app, int argc, const char* const* argv, std::ostream& out, std::ostream& log, bool colors) {
    constexpr int failure_status = 1;
    std::vector<std::string> arguments;
    for (int i = 1; i < argc; ++i) {
        arguments.emplace_back(argv[i]);
    }
    detail::SignalWatch watch;
    if (auto watched = watch.start(); !watched.has_value()) {
        log << watched.error() << '\n';
        return failure_status;
    }
    const auto ran = app.run(arguments, watch.token(), RunOptions{out, log, colors, false});
    if (!ran.has_value()) {
        log << ran.error().to_string() << '\n';
        return failure_status;
    }
    return 0;
}

inline int main(const App& app, int argc, const char* const* argv) {
    return main(app, argc, argv, std::cout, std::cerr, detail::shows_colors());
}

}  // namespace dicxx::roles
