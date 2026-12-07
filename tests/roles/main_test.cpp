// roles::main: the command line of the process, its exit status, and SIGINT and SIGTERM as the
// request to stop. Gore tests its Main through the program of its example
// (examples/shop/cmd/shop/main_test.go); here the function is also tested inside one process.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <csignal>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include "dicxx/roles/roles.hpp"

#include "roles/fixtures.hpp"

namespace {

using namespace fixtures;

// handler_of returns what the process does at a signal now.
auto handler_of(int signal) {
    struct sigaction current {};
    ::sigaction(signal, nullptr, &current);
    return current.sa_handler;
}

}  // namespace

// The process exits with status 0, or with status 1 after printing the reason.
TEST(exit_status) {
    Journal journal;
    const roles::App app = app_of(roles::bundled(), task_role(journal, "t"), failing_task(journal, "bad"));
    std::ostringstream out;
    std::ostringstream log;
    const char* const succeeds[] = {"program", "-ll", "error", ":t", "x"};
    CHECK_EQ(roles::main(app, 5, succeeds, out, log, false), 0);
    want_events(journal, {"task t(x)"});
    // a task that succeeds, with a quiet log
    CHECK_EQ(log.str(), "");

    const char* const unknown[] = {"program", ":nope"};
    CHECK_EQ(roles::main(app, 2, unknown, out, log, false), 1);
    CHECK(contains(log.str(), "unknown roles: nope\n\nAvailable roles:\n"));
    CHECK(contains(log.str(), "[ ] t, task fixtures::Task@t, defined at roles/fixtures.hpp:"));
    CHECK(log.str().ends_with("\n"));

    log.str("");
    const char* const fails[] = {"program", "-ll", "error", ":bad"};
    CHECK_EQ(roles::main(app, 4, fails, out, log, false), 1);
    CHECK_EQ(log.str(), "the task :bad failed: boom\n");
    CHECK_EQ(out.str(), "");

    const char* const help[] = {"program", "-lf", "json", ":help"};
    CHECK_EQ(roles::main(app, 4, help, out, log, false), 0);
    CHECK(out.str().starts_with("role application launcher\n"));

    // without a command line there is no role to launch
    const char* const nothing[] = {"program"};
    log.str("");
    CHECK_EQ(roles::main(app, 1, nothing, out, log, false), 1);
    CHECK(contains(log.str(), "no roles selected to launch"));
}

// A signal stops the services and ends the components, and the process ends with status 0. While
// the application shuts down, the signal has again the effect that it had before the launch: a
// second one would end the process at once.
TEST(a_signal_stops_the_application) {
    const auto interrupt = handler_of(SIGINT);
    const auto terminate = handler_of(SIGTERM);
    for (const int signal : {SIGINT, SIGTERM}) {
        Journal journal;
        Flag up;
        bool restored_while_stopping = false;
        bool handled_while_running = false;
        auto on_start = [&]() -> Outcome {
            handled_while_running = handler_of(SIGINT) != interrupt && handler_of(SIGTERM) != terminate;
            up.raise();
            return {};
        };
        auto on_stop = [&]() -> Outcome {
            restored_while_stopping = handler_of(SIGINT) == interrupt && handler_of(SIGTERM) == terminate;
            return {};
        };
        const Service service{"s", &journal, on_start, on_stop};
        const roles::App app = app_of(resource(journal, "r"), service_of(service), task_role(journal, "t", {str("r")}));
        std::ostringstream out;
        std::ostringstream log;
        int status = -1;
        {
            // the signal is sent to the process once the service runs
            std::jthread sender([&] {
                if (up.await()) {
                    ::kill(::getpid(), signal);
                }
            });
            const char* const argv[] = {"program", ":t", ":s"};
            status = roles::main(app, 3, argv, out, log, false);
        }
        CHECK_EQ(status, 0);
        want_events(journal, {"open r", "task t()", "start s()", "stop s", "close r"});
        CHECK(handled_while_running);
        CHECK(restored_while_stopping);
        CHECK(handler_of(SIGINT) == interrupt);
        CHECK(handler_of(SIGTERM) == terminate);
        // the log tells the story in order
        std::size_t at = 0;
        for (const std::string_view message : {"msg=\"Waiting for termination...\"", "msg=\"Termination requested\"",
                                               "msg=\"Role stopped\" role=s", "msg=\"Application finished\""}) {
            const std::size_t found = log.str().find(message, at);
            if (!CHECK(found != std::string::npos)) {
                std::fprintf(stderr, "    missing or out of order: %.*s\n%s\n", static_cast<int>(message.size()),
                             message.data(), log.str().c_str());
                break;
            }
            at = found;
        }
    }
    // nothing of the launcher listens any more
    CHECK_EQ(roles::detail::signal_pipe.load(), roles::detail::no_descriptor);
    CHECK_EQ(roles::detail::handlers_running.load(), 0);
}

// A launch that ends by itself leaves the signals as they were.
TEST(a_launch_without_a_signal_restores_the_handlers) {
    const auto interrupt = handler_of(SIGINT);
    const auto terminate = handler_of(SIGTERM);
    Journal journal;
    const roles::App app = app_of(task_role(journal, "t"));
    std::ostringstream out;
    std::ostringstream log;
    const char* const argv[] = {"program", ":t"};
    constexpr int launches = 3;
    for (int i = 0; i < launches; ++i) {
        CHECK_EQ(roles::main(app, 2, argv, out, log, false), 0);
    }
    CHECK(handler_of(SIGINT) == interrupt);
    CHECK(handler_of(SIGTERM) == terminate);
    CHECK_EQ(roles::detail::signal_pipe.load(), roles::detail::no_descriptor);
}
