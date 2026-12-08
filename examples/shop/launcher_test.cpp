// The shop as a role application, launched as a user launches it, inside the process of the test.
//
// After examples/shop/launcher_test.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c)
// 2026 Septimal Mind) at revision 742f5dd. The name of every case is that of the Go test it ports.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "launcher.hpp"

namespace {

using namespace dicxx;

struct Launched {
    std::string out;
    std::string log;
    std::expected<void, roles::LaunchError> outcome;

    bool ok() const { return outcome.has_value(); }
    std::string error() const { return outcome.has_value() ? std::string() : outcome.error().to_string(); }
};

// launch runs the shop with a command line and returns what its roles printed and what it logged.
// The services are stopped as soon as they have started.
Launched launch(const std::vector<std::string>& args) {
    std::ostringstream out;
    std::ostringstream log;
    auto outcome = shop::launcher().run(args, std::stop_token(), roles::RunOptions{out, log, false, true});
    return Launched{out.str(), log.str(), std::move(outcome)};
}

bool contains(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

// TempDir is a directory of the test, removed with it.
struct TempDir {
    TempDir() {
        std::string name = (std::filesystem::temp_directory_path() / "shop-launcher-test-XXXXXX").string();
        if (::mkdtemp(name.data()) != nullptr) {
            path = name;
        }
    }
    ~TempDir() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::filesystem::path path;
};

}  // namespace

// Every role of the shop can be assembled under every combination of its three axes. Nothing is
// constructed to find that out, and the compiler found it out before: the static_assert of
// launcher.hpp.
TEST(wiring) {
    const Report report = shop::launcher().check(roles::CheckConfig{});
    if (!CHECK(report.ok())) {
        std::fprintf(stderr, "%s\n", report.to_string().c_str());
    }
    CHECK(report.examined != 0);
#if DICXX_DEFINE_STATIC
    CHECK_EQ(std::string(shop::launcher_wiring.message), report.to_string());
#endif
}

TEST(seed) {
    Launched launched = launch({":seed", "alice:100", "bob:200"});
    REQUIRE(launched.ok());
    CHECK_EQ(launched.out, "order seed-1 for alice: 100 paid (recorded-1) at 2026-12-06T12:00:00Z\n"
                           "order seed-2 for bob: 200 paid (recorded-2) at 2026-12-06T12:00:00Z\n");
    // the task needs the order service and nothing of the API
    CHECK(!contains(launched.log, "data directory"));
    CHECK(contains(launched.log, "msg=\"Task finished\" task=seed"));

    // an option of the role, and an order that is none
    launched = launch({":seed", "--prefix=demo", "--", "carol:5"});
    CHECK(launched.ok());
    CHECK_EQ(launched.out, "order demo-1 for carol: 5 paid (recorded-1) at 2026-12-06T12:00:00Z\n");
    launched = launch({":seed", "carol"});
    CHECK_EQ(launched.error(), "the task :seed failed: \"carol\" is not an order: customer:amount expected");
}

// The health checks are those of the assembly that the command line selects.
TEST(health) {
    Launched launched = launch({":health"});
    CHECK(launched.ok());
    CHECK_EQ(launched.out, "repository: ok\n");

    // production storage: the application makes a data directory, checks it and removes it
    launched = launch({"-u", "repo:prod", ":health"});
    CHECK(launched.ok());
    CHECK_EQ(launched.out, "data directory: ok\nrepository: ok\n");
    const std::size_t created = launched.log.find("data directory created");
    const std::size_t removed = launched.log.find("data directory removed");
    CHECK(created != std::string::npos);
    CHECK(removed != std::string::npos && removed > created);

    // the real world: the payment service is an option of the application. The test plays the
    // service, in a thread of its own.
    std::atomic<bool> healthy = true;
    const auto payments = shop::http::Server::listen("127.0.0.1:0", [&healthy](const shop::http::Request& request) {
        const bool asked_for_health = request.method == "GET" && request.path == "/health";
        return shop::http::Response{asked_for_health && healthy ? shop::http::ok : shop::http::internal_error, ""};
    });
    REQUIRE(payments.has_value());
    const std::string url = "http://" + (*payments)->address();
    launched = launch({"-u", "world:real", "--payments-url=" + url, ":health"});
    CHECK(launched.ok());
    CHECK_EQ(launched.out, "payments: ok\nrepository: ok\n");
    healthy = false;
    launched = launch({"-u", "world:real", "-p", url, ":health"});
    CHECK_EQ(launched.error(), "the task :health failed: the application is not healthy");
    CHECK_EQ(launched.out, "payments: the payment service answered 500\nrepository: ok\n");
    // without the option there is no service to reach
    launched = launch({"-u", "world:real", ":health"});
    CHECK(contains(launched.out, "payments: \"/health\" is not an http address\n"));
}

// A data directory that the surroundings look after is named on the command line.
TEST(provided_scene) {
    const TempDir dir;
    REQUIRE(!dir.path.empty());
    const std::string option = "--data-dir=" + dir.path.string();
    Launched launched = launch({"-u", "repo:prod", "-u", "scene:provided", option, ":seed", "dan:7", ":health"});
    CHECK(launched.ok());
    CHECK_EQ(launched.out, "order seed-1 for dan: 7 paid (recorded-1) at 2026-12-06T12:00:00Z\n"
                           "data directory: ok\n"
                           "repository: ok\n");
    // the application made no directory of its own
    CHECK(!contains(launched.log, "data directory created"));
    // the order outlives the application
    launched = launch({"-u", "repo:prod", "-u", "scene:provided", option, ":seed", "dan:7"});
    CHECK_EQ(launched.error(), "the task :seed failed: order seed-1 exists already");
    CHECK_EQ(launched.out, "");
    // without the option the directory is the empty text, which is none
    launched = launch({"-u", "repo:prod", "-u", "scene:provided", ":health"});
    CHECK(contains(launched.error(), "the data directory \"\" is not a directory"));
}

// What the command line gets wrong is refused before anything is constructed.
TEST(command_line_mistakes) {
    const std::map<std::string, std::vector<std::string>> mistakes = {
        {"no roles selected to launch", {}},
        {"unknown roles: shop", {":shop"}},
        {"unknown choice \"staging\" of the axis", {"-u", "repo:staging", ":health"}},
        {"the arguments before the first role", {"--verbose", ":health"}},
        {"the arguments of the role :health", {":health", "now"}},
        {"the arguments of the role :api", {":api", "--port=1"}},
        {"the arguments of the role :seed", {":seed", "--force", "--", "a:1"}},
    };
    for (const auto& [want, args] : mistakes) {
        const Launched launched = launch(args);
        if (!CHECK(contains(launched.error(), want))) {
            std::fprintf(stderr, "    want \"%s\", got: %s\n", want.c_str(), launched.error().c_str());
        }
        // nothing ran
        CHECK_EQ(launched.out, "");
        CHECK(!contains(launched.log, "Planning finished"));
    }
}

// The help lists the options of the application and the roles with theirs. The whole text is
// recorded in launcher_help.txt.
TEST(help) {
    const Launched launched = launch({":help"});
    REQUIRE(launched.ok());
    for (const std::string_view part : {
             "shop example\n",
             "-d <dir>, --data-dir=<dir>\n        the data directory, with -u scene:provided",
             "  - repo: prod, dummy\n  - scene: managed, provided\n  - world: real, mock\n",
             ":api [options]\n\n  serve orders over HTTP until the application is stopped\n",
             "-l <host:port>, --listen=<host:port>",
             ":seed [options] <args>\n\n  place the orders given as customer:amount\n",
             ":health\n\n  run the health checks of this assembly once and fail if one fails\n",
             ":all-tasks <args>",
             ":all-roles <args>",
             ":help\n\n  show commandline help\n",
         }) {
        if (!CHECK(contains(launched.out, part))) {
            std::fprintf(stderr, "    the help lacks: %.*s\n", static_cast<int>(part.size()), part.data());
        }
    }
    std::ifstream recorded(DICXX_SHOP_LAUNCHER_HELP);
    REQUIRE(recorded.good());
    std::ostringstream text;
    text << recorded.rdbuf();
    CHECK_EQ(launched.out, text.str());
}

// All tasks at once: each gets the arguments of :all-tasks, and :seed accepts free arguments
// while :health takes none and ignores them.
TEST(all_tasks) {
    const Launched launched = launch({":all-tasks", "erin:9"});
    CHECK(launched.ok());
    CHECK_EQ(launched.out, "order seed-1 for erin: 9 paid (recorded-1) at 2026-12-06T12:00:00Z\n"
                           "repository: ok\n");
}
