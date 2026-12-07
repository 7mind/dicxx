// The shop as a program, as a user runs it: one process seeds an order and then serves; a signal
// stops the service and ends what the application had acquired, and the process ends with status
// 0. A command line that the program does not accept ends it with status 1 and the reason.
//
// After examples/shop/cmd/shop/main_test.go of Gore (github.com/7mind/gore, MIT licence, Copyright
// (c) 2026 Septimal Mind) at revision 742f5dd. The name of every case is that of the Go test it
// ports.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

#include "http.hpp"

namespace {

// patience bounds every wait of these tests. Nothing here sleeps for it: the tests wait for what
// the program prints and for its end.
constexpr std::chrono::seconds patience{60};

constexpr int no_descriptor = -1;

// Program is the launcher of the shop as a process. What it prints and what it logs is read
// through pipes.
class Program {
  public:
    explicit Program(const std::vector<std::string>& args) {
        constexpr int cannot_execute = 127;
        int out[2] = {no_descriptor, no_descriptor};
        int log[2] = {no_descriptor, no_descriptor};
        if (::pipe(out) != 0 || ::pipe(log) != 0) {
            return;
        }
        std::vector<std::string> words = {DICXX_SHOP_LAUNCHER};
        words.insert(words.end(), args.begin(), args.end());
        std::vector<char*> argv;
        for (std::string& word : words) {
            argv.push_back(word.data());
        }
        argv.push_back(nullptr);
        pid_ = ::fork();
        if (pid_ == 0) {
            ::dup2(out[1], STDOUT_FILENO);
            ::dup2(log[1], STDERR_FILENO);
            for (const int descriptor : {out[0], out[1], log[0], log[1]}) {
                ::close(descriptor);
            }
            ::execv(argv[0], argv.data());
            ::_exit(cannot_execute);
        }
        ::close(out[1]);
        ::close(log[1]);
        out_from_ = out[0];
        log_from_ = log[0];
    }

    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // A program that still runs when its test is over is ended.
    ~Program() {
        if (pid_ > 0 && !ended_) {
            ::kill(pid_, SIGKILL);
            ::waitpid(pid_, nullptr, 0);
        }
        for (const int descriptor : {out_from_, log_from_}) {
            if (descriptor != no_descriptor) {
                ::close(descriptor);
            }
        }
    }

    bool started() const { return pid_ > 0; }

    // next_line returns the next line that the program printed, without its end; nothing when the
    // program printed no further line in time.
    std::optional<std::string> next_line() {
        auto line_end = [&] { return out_.find('\n', read_); };
        if (!pump([&] { return line_end() != std::string::npos; })) {
            return std::nullopt;
        }
        const std::size_t end = line_end();
        std::string line = out_.substr(read_, end - read_);
        read_ = end + 1;
        return line;
    }

    // log_gets waits until the log has the given text.
    bool log_gets(std::string_view text) {
        return pump([&] { return log_.find(text) != std::string::npos; });
    }

    void signal(int number) { ::kill(pid_, number); }

    // wait returns the exit status of the program, after everything it wrote was read; nothing
    // when it did not end in time, or was ended by a signal.
    std::optional<int> wait() {
        pump([&] { return out_from_ == no_descriptor && log_from_ == no_descriptor; });
        const auto deadline = std::chrono::steady_clock::now() + patience;
        int status = 0;
        for (;;) {
            const pid_t waited = ::waitpid(pid_, &status, WNOHANG);
            if (waited == pid_) {
                ended_ = true;
                break;
            }
            if (waited < 0 || std::chrono::steady_clock::now() > deadline) {
                return std::nullopt;
            }
            ::poll(nullptr, 0, poll_interval_ms);
        }
        if (!WIFEXITED(status)) {
            return std::nullopt;
        }
        return WEXITSTATUS(status);
    }

    // out and log are what the program printed and logged, as far as it was read.
    const std::string& out() const { return out_; }
    const std::string& log() const { return log_; }

  private:
    static constexpr int poll_interval_ms = 5;

    // pump reads what the program writes until the condition holds. It gives up when the patience
    // ends, or when the program has closed both pipes and the condition still does not hold.
    template <class Done> bool pump(Done done) {
        const auto deadline = std::chrono::steady_clock::now() + patience;
        while (!done()) {
            if (out_from_ == no_descriptor && log_from_ == no_descriptor) {
                return false;
            }
            const auto now = std::chrono::steady_clock::now();
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
            if (left.count() <= 0) {
                return false;
            }
            // poll ignores an entry whose descriptor is negative
            pollfd waited[2] = {{out_from_, POLLIN, 0}, {log_from_, POLLIN, 0}};
            const int ready = ::poll(waited, std::size(waited), static_cast<int>(left.count()));
            if (ready < 0 && errno == EINTR) {
                continue;
            }
            if (ready <= 0) {
                return false;
            }
            read_some(out_from_, out_, waited[0].revents);
            read_some(log_from_, log_, waited[1].revents);
        }
        return true;
    }

    static void read_some(int& from, std::string& into, short events) {
        constexpr std::size_t chunk = 4096;
        if (from == no_descriptor || events == 0) {
            return;
        }
        char buffer[chunk];
        const ssize_t got = ::read(from, buffer, sizeof(buffer));
        if (got > 0) {
            into.append(buffer, static_cast<std::size_t>(got));
        } else if (got == 0 || errno != EINTR) {
            ::close(from);
            from = no_descriptor;
        }
    }

    pid_t pid_ = -1;
    bool ended_ = false;
    int out_from_ = no_descriptor;
    int log_from_ = no_descriptor;
    std::string out_;
    std::string log_;
    // read_ is how much of out_ was handed out as lines
    std::size_t read_ = 0;
};

bool contains(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

struct Ran {
    std::string out;
    std::string log;
    std::optional<int> status;
};

// run starts the program with a command line and waits for its end.
Ran run(const std::vector<std::string>& args) {
    Program program(args);
    const std::optional<int> status = program.wait();
    return Ran{program.out(), program.log(), status};
}

void seed_serve_and_signal(int signal) {
    using shop::http::call;
    constexpr std::string_view announcement = "listening on ";
    constexpr std::string_view created = "msg=\"data directory created\" app=shop dir=";
    Program program({"-u", "repo:prod", ":seed", "alice:100", ":api", "--listen=127.0.0.1:0"});
    REQUIRE(program.started());

    // what the roles print: the receipt of the task, then the address of the service
    const std::optional<std::string> receipt = program.next_line();
    REQUIRE(receipt.has_value());
    CHECK_EQ(*receipt, "order seed-1 for alice: 100 paid (recorded-1) at 2026-12-06T12:00:00Z");
    const std::optional<std::string> address = program.next_line();
    REQUIRE(address.has_value());
    REQUIRE(address->starts_with(announcement));
    const std::string base = address->substr(announcement.size());

    auto order = [&](const std::string& id, const std::string& customer, const std::string& amount) {
        return call("POST", base + "/orders", "id=" + id + "&customer=" + customer + "&amount=" + amount);
    };
    const auto placed = order("o-1", "carol", "300");
    REQUIRE(placed.has_value());
    CHECK_EQ(placed->status, shop::http::ok);
    CHECK_EQ(placed->body, "order o-1 for carol: 300 paid (recorded-2) at 2026-12-06T12:00:00Z\n");
    // the task and the service use one repository: the service knows the order that the task placed
    const auto again = order("seed-1", "alice", "100");
    REQUIRE(again.has_value());
    CHECK_EQ(again->status, shop::http::conflict);
    CHECK(contains(again->body, "order seed-1 exists already"));
    // refused before it reaches the application: it does not count as a request
    const auto refused = order("x", "", "");
    REQUIRE(refused.has_value());
    CHECK_EQ(refused->status, shop::http::bad_request);
    const auto health = call("GET", base + "/health", "");
    REQUIRE(health.has_value());
    CHECK_EQ(health->status, shop::http::ok);
    CHECK_EQ(health->body, "data directory: ok\nrepository: ok\n");
    const auto nowhere = call("GET", base + "/nowhere", "");
    REQUIRE(nowhere.has_value());
    CHECK_EQ(nowhere->status, shop::http::not_found);

    // the seeded order is in the data directory, which the log names
    REQUIRE(program.log_gets(created));
    const std::size_t dir_start = program.log().find(created) + created.size();
    REQUIRE(program.log_gets("\"Waiting for termination...\""));
    const std::filesystem::path dir = program.log().substr(dir_start, program.log().find('\n', dir_start) - dir_start);
    CHECK(std::filesystem::exists(dir / "seed-1.order"));

    program.signal(signal);
    const std::optional<int> status = program.wait();
    if (!CHECK(status.has_value())) {
        std::fprintf(stderr, "    the program did not end by itself after the signal:\n%s\n", program.log().c_str());
        return;
    }
    CHECK_EQ(*status, 0);

    // the service was stopped first, then what the application had acquired was ended
    std::size_t at = 0;
    for (const std::string_view message :
         {"msg=\"Waiting for termination...\"", "msg=\"Termination requested\"",
          "msg=\"the API stops\" app=shop requests=2", "msg=\"Role stopped\" role=api",
          "msg=\"data directory removed\"", "msg=\"Application finished\""}) {
        const std::size_t found = program.log().find(message, at);
        if (!CHECK(found != std::string::npos)) {
            std::fprintf(stderr, "    missing or out of order in the log: %.*s\n%s\n", static_cast<int>(message.size()),
                         message.data(), program.log().c_str());
            break;
        }
        at = found;
    }
    CHECK(!std::filesystem::exists(dir));
}

}  // namespace

TEST(seed_serve_and_signal_interrupt) { seed_serve_and_signal(SIGINT); }

TEST(seed_serve_and_signal_terminate) { seed_serve_and_signal(SIGTERM); }

// A command line that the program does not accept ends it with status 1 and the reason.
TEST(exit_status) {
    Ran ran = run({":nope"});
    CHECK(ran.status == 1);
    CHECK_EQ(ran.out, "");
    CHECK(contains(ran.log, "unknown roles: nope\n\nAvailable roles:\n"));
    CHECK(contains(ran.log, "[ ] seed, task shop::Seed, defined at shop/launcher.hpp:"));

    // a task that fails
    ran = run({":seed", "alice"});
    CHECK(ran.status == 1);
    CHECK_EQ(ran.out, "");
    CHECK(contains(ran.log, "the task :seed failed: \"alice\" is not an order"));

    // a task that succeeds, with a quiet log
    ran = run({"-ll", "error", ":health"});
    CHECK(ran.status == 0);
    CHECK_EQ(ran.out, "repository: ok\n");
    CHECK_EQ(ran.log, "");

    // the help
    ran = run({"-lf", "json", ":help"});
    CHECK(ran.status == 0);
    CHECK(ran.out.starts_with("shop example\n"));
    CHECK(contains(ran.log, "{\"time\":\""));
}
