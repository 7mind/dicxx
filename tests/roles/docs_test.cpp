// What docs/roles.md shows as code. The pieces are the files of doc/, which the document quotes
// word for word (the build checks that: the test docs.roles.quotes) and which are compiled here
// and run.
//
// The application is that of roles/example_test.go of Gore (github.com/7mind/gore, MIT licence,
// Copyright (c) 2026 Septimal Mind) at revision 742f5dd, and the cases example, the_example_is_wired
// and example_shutdown_initiator port Example, TestTheExampleIsWired and ExampleShutdownInitiator.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <expected>
#include <sstream>
#include <stop_token>
#include <string>
#include <thread>

#include "dicxx/roles/roles.hpp"

namespace {

#include "roles/doc/components.inc"

#include "roles/doc/app.inc"

#include "roles/doc/check.inc"

#include "roles/doc/worker.inc"

}  // namespace

// One launch runs the roles that its command line names:
//
//     shop -u repo:prod :migrate 42 :api --listen=:8080
TEST(example) {
#include "roles/doc/launch.inc"
    CHECK(launched.has_value());
    CHECK_EQ(out.str(), "connect to postgres\n"
                        "migrate postgres to version 42\n"
                        "serve postgres on :8080\n"
                        "stop serving\n"
                        "disconnect from postgres\n");
    CHECK(log.str().find("level=INFO msg=\"Role stopped\" role=api") != std::string::npos);
}

TEST(the_example_is_wired) {
    const dicxx::Report everything = shop().check(dicxx::roles::CheckConfig{});
    CHECK(everything.ok());
    CHECK(everything.examined != 0);
    CHECK_EQ(std::string(wiring.message), everything.to_string());

#include "roles/doc/report.inc"
    CHECK(report.ok());
}

// What a role returns as an error ends the launch, with the name of the role.
TEST(the_example_refuses_what_its_roles_refuse) {
    std::ostringstream out;
    std::ostringstream log;
    const dicxx::roles::RunOptions options{.out = out, .log = log, .exit_immediately = true};
    auto launched = shop().run({":migrate"}, std::stop_token(), options);
    REQUIRE(!launched.has_value());
    CHECK_EQ(launched.error().to_string(), "the task :migrate failed: one version expected");
    launched = shop().run({":api"}, std::stop_token(), options);
    REQUIRE(!launched.has_value());
    CHECK_EQ(launched.error().to_string(), "the service :api failed to start: no address to listen on: give --listen");
    launched = shop().run({":api", "--port=1"}, std::stop_token(), options);
    REQUIRE(!launched.has_value());
    CHECK(launched.error().to_string().starts_with("the arguments of the role :api: unknown option \"port\""));
    CHECK_EQ(out.str(), "");
}

// A component ends the application through the ShutdownInitiator: the launcher waits until the
// worker says that it is done.
TEST(example_shutdown_initiator) {
    using namespace dicxx;
    const roles::App app{
        .module = module(make<Worker>()),
        .roles = roles::service<Worker>(roles::Descriptor{.id = "worker"}),
    };
    std::ostringstream out;
    std::ostringstream log;
    const auto launched = app.run({":worker"}, std::stop_token(), roles::RunOptions{.out = out, .log = log});
    CHECK(launched.has_value());
    CHECK_EQ(out.str(), "work\nstop\n");
    CHECK(log.str().find("msg=\"Shutdown initiated by the application\"") != std::string::npos);
}
