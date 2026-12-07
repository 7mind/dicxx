// The role launcher: which roles a command line starts, in which order, with which arguments, what
// the launcher provides to them, how they are stopped, and what a failure does.
//
// After roles/roles_test.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd. The name of every case is that of the Go test it ports; the cases at
// the end have no counterpart there.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <any>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "dicxx/roles/roles.hpp"

#include "roles/fixtures.hpp"
#include "roles/json.hpp"

namespace {

using namespace fixtures;

Outcome fail() { return std::unexpected(boom); }
Outcome throws() { throw std::runtime_error("oops"); }

// thrown returns what an exception says, the exception being what a failure carries.
std::string thrown(const std::exception_ptr& exception) {
    if (exception == nullptr) {
        return "no exception";
    }
    try {
        std::rethrow_exception(exception);
    } catch (const std::runtime_error& error) {
        return std::string("runtime_error: ") + error.what();
    } catch (...) {
        return "another exception";
    }
}

}  // namespace

// ---- launching ----

// Upstream "be able to start roles": the roles of the command line are started, with what they
// need, and everything is released in the reverse order.
TEST(start_roles) {
    Journal journal;
    roles::App app =
        app_of(resource(journal, "db"), resource(journal, "cache", {str("db")}), resource(journal, "unused"),
               task_role(journal, "migrate", {str("db")}), service_role(journal, "api", {str("cache")}),
               service_role(journal, "other", {str("unused")}));
    app.name = "test";
    must_run(app, {":api", ":migrate"});
    // the task runs first although the service is named first; what no selected role needs is not made
    want_events(journal,
                {"open db", "open cache", "task migrate()", "start api()", "stop api", "close cache", "close db"});
}

TEST(order_and_arguments) {
    Journal journal;
    const roles::App app = app_of(task_role(journal, "t1"), task_role(journal, "t2"), service_role(journal, "s1"),
                                  service_role(journal, "s2"), service_role(journal, "s3"));
    must_run(app, {":s2", "--port=1", "x", ":t2", "-f", ":s1", ":t1", "-p", "2", "--", "-free", ":s3"});
    // the tasks in the order of the command line, then the services in that order, stopped in reverse
    want_events(journal, {"task t2(-f)", "task t1(-free,p=2)", "start s2(x,port=1)", "start s1()", "start s3()",
                          "stop s3", "stop s1", "stop s2"});
}

// A role keeps the name under which the options were given: both names of an option match.
TEST(role_reads_its_options) {
    Journal journal;
    std::string port;
    bool force = false;
    const Task read{"read", &journal, [&](const cli::EntrypointArgs& args) -> Outcome {
                        port = args.find_value(port_option()).value_or(cli::RawValue{}).value;
                        force = args.has_flag(force_option());
                        return {};
                    }};
    const roles::App app = app_of(make<Task>().from_value(read), roles::task<Task>(descriptor("read")));
    must_run(app, {":read", "-p", "8080", "--force"});
    CHECK_EQ(port, "8080");
    CHECK(force);
}

TEST(required_roles) {
    Journal journal;
    roles::App app = app_of(task_role(journal, "always"), task_role(journal, "extra"), service_role(journal, "svc"));
    cli::EntrypointArgs by_default;
    by_default.free_args = {"default"};
    app.required_roles = {cli::RoleArgs{"always", by_default}, cli::RoleArgs{"always", {}}};
    must_run(app, {":extra"});
    // after the roles of the command line, once
    want_events(journal, {"task extra()", "task always(default)"});

    // named on the command line, the role takes its arguments from there
    journal.clear();
    must_run(app, {":always", "mine", ":extra"});
    want_events(journal, {"task always(mine)", "task extra()"});

    // the required roles alone are enough to launch
    journal.clear();
    must_run(app, {});
    want_events(journal, {"task always(default)"});
}

TEST(rejected_command_lines) {
    Journal journal;
    const roles::App app =
        app_of(task_role(journal, "known"), service_role(journal, "svc"),
               make<Task>().named("strict").from_value(Task{"strict", &journal}),
               roles::task<Task>(roles::Descriptor{.id = "strict"}).named("strict"),
               make<int>().tagged(Repo::prod).from_value(1));
    struct Refusal {
        std::vector<std::string> args;
        std::vector<std::string_view> parts;
    };
    const std::vector<Refusal> refusals = {
        {{":nope", ":known", ":neither"},
         {"unknown roles: nope, neither",
          "Available roles:\n[ ] known, task fixtures::Task@known, defined at roles/fixtures.hpp:",
          "[ ] svc, service fixtures::Service@svc"}},
        {{}, {"no roles selected to launch", "`:roleName`", "Available roles:\n[ ] known"}},
        {{"-u", "repo:prod"}, {"no roles selected to launch"}},
        {{":known", ":svc", ":known"},
         {"duplicated roles: known", "General commandline format:",
          "ROLE is :role-name [OPTION...] [--] [<role-argument>...]"}},
        {{"-x", ":known"}, {"the arguments before the first role: unknown option \"x\"", "Try ':help'"}},
        {{"stray", ":known"}, {"the arguments before the first role: unexpected arguments: stray"}},
        {{"-u", ":known"}, {"the option -u, --use needs a value"}},
        {{":known", "--nope=1"}, {"the arguments of the role :known: unknown option \"nope\"", "Try ':help'"}},
        {{":known", "-p"}, {"the arguments of the role :known: the option -p, --port needs a value"}},
        {{":known", "-f", "x"}, {"the flag -f, -force takes no value, but was given \"x\""}},
        {{":strict", "free"}, {"the arguments of the role :strict: unexpected arguments: free"}},
        {{":strict", "-f"}, {"the arguments of the role :strict: unknown option \"f\""}},
        {{"-ll", "loud", ":known"}, {"unknown log level \"loud\" (levels: trace, debug, info, warn, error, critical)"}},
        {{"--log-format=xml", ":known"}, {"unknown log format \"xml\" (formats: text, json)"}},
    };
    for (const Refusal& refusal : refusals) {
        const Launched launched = want_error(app, refusal.args, refusal.parts);
        // nothing is logged for a command line that is refused
        CHECK_EQ(launched.log, "");
    }
    // nothing ran and nothing was constructed for any of them
    want_events(journal, {});

    const roles::App empty = app_of(make<int>().from_value(1));
    want_error(empty, {":x"}, {"unknown roles: x\n\nthe application declares no roles"});
    want_error(empty, {}, {"no roles selected to launch", "the application declares no roles"});
}

// Upstream "reject roles whose ids clash, failing early in the launcher lifecycle".
TEST(role_name_clash) {
    Journal journal;
    const roles::Descriptor clashing = descriptor("clashing");
    const roles::App app = app_of(make<Task>().named("a").from_value(Task{"a", &journal}),
                                  roles::task<Task>(clashing).named("a"),
                                  make<Service>().named("b").from_value(Service{"b", &journal}),
                                  roles::service<Service>(clashing).named("b"), task_role(journal, "fine"));
    want_error(app, {":fine"},
               {"role name clash: \"clashing\" is declared by fixtures::Task@a at roles/roles_test.cpp:",
                "and by fixtures::Service@b at roles/roles_test.cpp:", "every role needs a name of its own"});
    want_events(journal, {});

    // one component under one name, bound differently under different conditions, is one role; so
    // is a role that is declared twice
    const roles::App one = app_of(make<Task>().tagged(Repo::prod).from_value(Task{"prod", &journal}),
                                  make<Task>().tagged(Repo::dummy).from_value(Task{"dummy", &journal}),
                                  roles::task<Task>(clashing), roles::task<Task>(clashing));
    must_run(one, {"-u", "repo:dummy", ":clashing"});
    want_events(journal, {"task dummy()"});
}

// One component under two names is a mistake of the declaration: a role that forgets the name of
// its component is written so, and would run the component of another role. Gore, where a binding
// declares its role, accepts two conditional bindings of one key with two descriptors, and starts
// under either name the binding that the activation selects; a role beside the module cannot say
// under which condition a name holds. A second component of the type has a name.
TEST(one_component_is_one_role) {
    Journal journal;
    const roles::App twice =
        app_of(make<Task>().from_value(Task{"t", &journal}), roles::task<Task>(descriptor("daily")),
               roles::task<Task>(descriptor("weekly")), task_role(journal, "fine"));
    want_error(twice, {":fine"},
               {"the component fixtures::Task is declared as the role \"daily\" at roles/roles_test.cpp:",
                "and as the role \"weekly\" at roles/roles_test.cpp:", "every role needs a component of its own"});
    CHECK(!twice.check(roles::CheckConfig{}).ran());
    want_events(journal, {});

    const roles::App named = app_of(make<Task>().named("daily").from_value(Task{"d", &journal}),
                                    roles::task<Task>(descriptor("daily")).named("daily"),
                                    make<Task>().named("weekly").from_value(Task{"w", &journal}),
                                    roles::task<Task>(descriptor("weekly")).named("weekly"));
    must_run(named, {":weekly", ":daily"});
    want_events(journal, {"task w()", "task d()"});
}

TEST(descriptor_mistakes) {
    Journal journal;
    const cli::ParserDef bad = cli::options(cli::flag("x", "", ""), cli::flag("x", "", ""));
    const std::map<std::string, roles::Descriptor> mistakes = {
        {"a role needs a name: the id of its descriptor is empty", roles::Descriptor{.id = ""}},
        {"the role name \":colon\" must not start with a colon or contain a space", roles::Descriptor{.id = ":colon"}},
        {"the role name \"two words\" must not start with a colon or contain a space",
         roles::Descriptor{.id = "two words"}},
        {"the options of the role \"opts\": the option name \"x\" is declared twice",
         roles::Descriptor{.id = "opts", .options = bad}},
    };
    for (const auto& [want, described] : mistakes) {
        const roles::App app = app_of(make<Task>().from_value(Task{"", &journal}), roles::task<Task>(described),
                                      task_role(journal, "fine"));
        want_error(app, {":fine"}, {want, "the role fixtures::Task declared at roles/roles_test.cpp:"});
    }
    want_events(journal, {});
}

// ---- activation ----

namespace {

roles::App activation_app(Journal& journal) {
    Journal* events = &journal;
    return app_of(
        make<std::string>().named("repo").tagged(Repo::prod).from_value("postgres"),
        make<std::string>().named("repo").tagged(Repo::dummy).from_value("memory"),
        make<std::string>().named("world").tagged(World::real).from_value("internet"),
        make<std::string>().named("world").tagged(World::mock).from_value("fake"),
        make<Task>()
            .from([events](const std::string& repo, const std::string& world) {
                return Task{"show", events, [=](const cli::EntrypointArgs&) -> Outcome {
                                events->add(repo + "+" + world);
                                return {};
                            }};
            })
            .annotate_arg(0, "repo")
            .annotate_arg(1, "world"),
        roles::task<Task>(roles::Descriptor{.id = "show"}),
        make<Task>().named("plain").from_value(Task{"plain", events}),
        roles::task<Task>(roles::Descriptor{.id = "plain"}).named("plain"));
}

}  // namespace

// Upstream "override config activations from command-line": a choice of the command line selects
// the binding, and replaces the default of the application.
TEST(activation) {
    Journal journal;
    roles::App app = activation_app(journal);
    must_run(app, {"-u", "repo:dummy", "--use=world:mock", ":show"});
    want_events(journal, {"task show()", "memory+fake"});

    journal.clear();
    app.default_activation = Activation{Repo::prod, World::real};
    must_run(app, {":show"});
    must_run(app, {"-u", "world:mock", ":show"});
    // the same choice twice is one choice
    must_run(app, {"-u", "repo:dummy", "-u", "repo:dummy", ":show"});
    want_events(journal, {"task show()", "postgres+internet", "task show()", "postgres+fake", "task show()",
                          "memory+internet"});
}

TEST(activation_mistakes) {
    Journal journal;
    const roles::App app = activation_app(journal);
    struct Refusal {
        std::vector<std::string> args;
        std::vector<std::string_view> parts;
    };
    const std::vector<Refusal> refusals = {
        {{"-u", "repo", ":show"},
         {"invalid axis choice \"repo\": the syntax is axisName:axisChoice, as in repo:prod"}},
        {{"-u", "repo:", ":show"}, {"invalid axis choice \"repo:\""}},
        // ":prod" starts a role
        {{"-u", ":prod", ":show"}, {"the option -u, --use needs a value"}},
        {{"-u", "mode:test", ":show"},
         {"unknown axis \"mode\"; the application has repo:(prod|dummy) world:(real|mock)"}},
        {{"-u", "repo:staging", ":show"}, {"unknown choice \"staging\" of the axis \"repo\" (choices: prod, dummy)"}},
        {{"-u", "repo:prod", "-u", "world:mock", "-u", "repo:dummy", ":show"},
         {"conflicting choices, one choice can be activated on each axis: repo: prod, dummy"}},
        // planning decides whether an open axis matters
        {{"-u", "repo:prod", ":show"}, {"std::string@world"}},
    };
    for (const Refusal& refusal : refusals) {
        want_error(app, refusal.args, refusal.parts);
    }
    want_events(journal, {});

    // a role that does not depend on the open axes runs, and the launcher says what is open
    Launched launched = must_run(app, {"-u", "repo:prod", ":plain"});
    CHECK(contains(launched.log, "level=WARN msg=\"Some axes have no choice, neither on the command line nor by "
                                 "default\" axes=world:(real|mock)"));
    want_events(journal, {"task plain()"});
    launched = must_run(app, {"-u", "repo:prod", "-u", "world:real", ":plain"});
    CHECK(!contains(launched.log, "Some axes have no choice"));

    const roles::App none = app_of(task_role(journal, "t"));
    want_error(none, {"-u", "repo:prod", ":t"}, {"unknown axis \"repo\": the application has no axes"});
}

// ---- logging ----

TEST(log_options) {
    Journal journal;
    roles::App app = app_of(task_role(journal, "t"), service_role(journal, "s"));
    app.name = "shop";
    app.version = "1.2";

    const Launched info = must_run(app, {":t", ":s"});
    for (const std::string_view want : {
             "level=INFO msg=\"Application is about to start\" name=shop version=1.2",
             "level=INFO msg=Roles launching=\"[t s]\" available=\"[s t]\"",
             "level=INFO msg=\"Planning finished\" activation=(empty) steps=2",
             "level=INFO msg=\"Going to run tasks\" tasks=1",
             "level=INFO msg=\"Task is about to start\" task=t",
             "level=INFO msg=\"Task finished\" task=t",
             "level=INFO msg=\"Going to run services\" services=1",
             "level=INFO msg=\"Role is about to initialize\" role=s",
             "level=INFO msg=\"Role initialized\" role=s",
             "level=INFO msg=\"Going to shut down...\"",
             "level=INFO msg=\"Role stopped\" role=s",
             "level=INFO msg=\"Application finished\"",
         }) {
        if (!CHECK(contains(info.log, want))) {
            std::fprintf(stderr, "    the log lacks: %.*s\n%s\n", static_cast<int>(want.size()), want.data(),
                         info.log.c_str());
        }
    }
    // no debug lines at the default level, and nothing on the output of the roles
    CHECK(!contains(info.log, "level=DEBUG"));
    CHECK_EQ(info.out, "");
    // every line begins with the time, in UTC
    CHECK(info.log.starts_with("time=20"));
    CHECK(contains(info.log, "Z level=INFO msg="));
    CHECK(contains(must_run(app, {":t"}).log, "msg=\"No services to run, exiting...\""));

    const Launched debug = must_run(app, {"-ll", "DEBUG", ":t"});
    CHECK(contains(debug.log, "level=DEBUG msg=Plan plan=\"plan for fixtures::Task@t"));
    CHECK_EQ(must_run(app, {"--log-level-root=error", ":t", ":s"}).log, "");
    CHECK_EQ(must_run(app, {"-ll", "critical", ":t"}).log, "");
    CHECK(contains(must_run(app, {"-lf", "TEXT", ":t"}).log, "level=INFO msg=\"Task finished\" task=t"));

    const Launched structured = must_run(app, {"-lf", "json", "-ll", "trace", ":t"});
    std::istringstream lines(structured.log);
    std::string line;
    int count = 0;
    while (std::getline(lines, line)) {
        ++count;
        const auto record = json::parse_object(line);
        if (!CHECK(record.has_value())) {
            std::fprintf(stderr, "    not a JSON log line: %s (%s)\n", line.c_str(), record.error().c_str());
            continue;
        }
        CHECK(record->contains("time"));
        CHECK(record->contains("level"));
        CHECK(record->contains("msg"));
    }
    constexpr int at_least = 5;
    CHECK(count >= at_least);
    CHECK(contains(structured.log, "\"msg\":\"Roles\",\"launching\":[\"t\"],\"available\":[\"s\",\"t\"]"));
    CHECK(contains(structured.log, "\"msg\":\"Planning finished\",\"activation\":\"(empty)\",\"steps\":1"));
    CHECK(contains(structured.log, "\"level\":\"DEBUG\",\"msg\":\"Plan\","
                                   "\"plan\":\"plan for fixtures::Task@t under the activation (empty)\\n  make "));
}

// The logger of the launcher is a component of the application, with all its levels; an
// application that binds a logger of its own gets its own.
TEST(logger_component) {
    Journal journal;
    Journal* events = &journal;
    auto logging = [events](roles::Logger& log) {
        auto run = [&log](const cli::EntrypointArgs&) -> Outcome {
            log.trace("finest");
            log.critical("worst");
            log.debug("fine", {{"answer", 42}, {"empty", ""}, {"quoted", "a \"b\" c"}});
            return {};
        };
        return Task{"log", events, run};
    };
    roles::App app = app_of(make<Task>().from(logging), roles::task<Task>(roles::Descriptor{.id = "log"}));
    Launched launched = must_run(app, {"-ll", "trace", ":log"});
    for (const std::string_view want :
         {"level=TRACE msg=finest", "level=CRITICAL msg=worst",
          "level=DEBUG msg=fine answer=42 empty=\"\" quoted=\"a \\\"b\\\" c\""}) {
        CHECK(contains(launched.log, want));
    }
    launched = must_run(app, {"-ll", "debug", ":log"});
    CHECK(!contains(launched.log, "finest"));
    CHECK(contains(launched.log, "msg=fine"));

    std::ostringstream own;
    const roles::Logger own_logger(own, roles::Level::info, roles::Format::text);
    app.module = module(app.module, make<roles::Logger>().from_value(own_logger));
    launched = must_run(app, {"-ll", "trace", ":log"});
    // the application's logger was used by the application, and the launcher's by the launcher
    CHECK(contains(own.str(), "msg=worst"));
    CHECK(!contains(own.str(), "msg=finest"));
    CHECK(!contains(launched.log, "msg=worst"));
    CHECK(contains(launched.log, "msg=\"Task finished\" task=log"));
}

// ---- what the launcher provides ----

// Upstream "roles do have access to selected components from MainAppModule".
TEST(launcher_components) {
    Journal journal;
    Journal* events = &journal;
    const cli::ArgDef tenant = cli::arg("tenant", "t", "the tenant to serve", "<name>");
    struct Seen {
        cli::RoleAppArgs args;
        roles::Info info;
        std::string activation;
        roles::AppInfo app;
        bool colors = true;
        bool shutdown_initiated = true;
        bool stop_possible = true;
    };
    Seen got;
    auto inspect = [&got, events](const cli::RoleAppArgs& args, const roles::Info& info,
                                  const roles::ActivationInfo& activation, const roles::AppInfo& about,
                                  roles::Output out, roles::ShutdownInitiator shutdown, std::stop_token stop) {
        got = Seen{.args = args,
                   .info = info,
                   .activation = activation.to_string(),
                   .app = about,
                   .colors = out.colors,
                   .shutdown_initiated = shutdown.initiated(),
                   .stop_possible = stop.stop_possible()};
        auto run = [out](const cli::EntrypointArgs&) -> Outcome {
            out.print("printed by the role");
            return {};
        };
        return Task{"inspect", events, run};
    };
    roles::App app = app_of(make<Task>().from(inspect), roles::task<Task>(descriptor("inspect")),
                            service_role(journal, "svc"), make<int>().tagged(Repo::prod).from_value(1));
    app.name = "shop";
    app.version = "7";
    app.options = cli::options(tenant);
    app.required_roles = {cli::RoleArgs{"svc", {}}};

    const Launched launched = must_run(app, {"--tenant=acme", ":inspect", "a", "-f"});
    CHECK_EQ(launched.out, "printed by the role");
    CHECK(!got.colors);
    // the option of the application
    CHECK_EQ(got.args.global_parameters.find_value(tenant).value_or(cli::RawValue{}).value, "acme");
    // the parsed command line, with the required roles
    REQUIRE_EQ(got.args.roles.size(), std::size_t{2});
    CHECK_EQ(got.args.roles[0].role, "inspect");
    CHECK(got.args.roles[0].role_parameters.free_args == std::vector<std::string>{"a"});
    CHECK_EQ(got.args.roles[1].role, "svc");
    CHECK(got.app == (roles::AppInfo{"shop", "7"}));
    CHECK_EQ(got.activation, "repo:(prod|dummy)");
    CHECK(!got.shutdown_initiated);
    // the launch of the test cannot be stopped from outside: its token is connected to nothing
    CHECK(!got.stop_possible);
    auto ids = [](const std::vector<roles::Role>& listed) {
        std::vector<std::string> out;
        for (const roles::Role& role : listed) {
            out.push_back(role.descriptor().id + ":" + std::string(roles::to_string(role.kind())));
        }
        return joined(out, " ");
    };
    CHECK_EQ(ids(got.info.available), "inspect:task svc:service");
    CHECK_EQ(ids(got.info.required), "inspect:task svc:service");
    const std::string listed = got.info.to_string();
    CHECK(listed.starts_with("[+] inspect, task fixtures::Task, defined at roles/roles_test.cpp:"));
    CHECK(contains(listed, "\n[+] svc, service fixtures::Service@svc, defined at roles/fixtures.hpp:"));
    CHECK_EQ(std::ranges::count(listed, '\n'), 1);

    // an option of the application that the launcher has already is a mistake of the declaration
    app.options = cli::options(cli::flag("u", "", ""));
    want_error(app, {":inspect"},
               {"the options of the application are declared wrongly: the option name \"u\" is declared twice"});
}

// The position of a role is where the application declares it, not a line of the library.
TEST(origin_of_a_role) {
    Journal journal;
    const std::uint_least32_t line = std::source_location::current().line();
    const roles::Role direct = roles::service<Service>(descriptor("direct"));
    const Part helper = task_role(journal, "helper");
    CHECK(std::string_view(direct.origin().file_name()).ends_with("roles/roles_test.cpp"));
    CHECK_EQ(direct.origin().line(), line + 1);
    CHECK_EQ(direct.to_string(),
             "direct, service fixtures::Service, defined at roles/roles_test.cpp:" + std::to_string(line + 1));
    // a role that a helper declares has the position of the declaration inside the helper
    REQUIRE_EQ(helper.roles.declared().size(), std::size_t{1});
    CHECK(std::string_view(helper.roles.declared()[0].origin().file_name()).ends_with("roles/fixtures.hpp"));
    for (const roles::Role& role : roles::bundled().declared()) {
        CHECK(role.bundled());
        CHECK(std::string_view(role.origin().file_name()).ends_with("dicxx/roles/bundled.hpp"));
    }
    CHECK(!direct.bundled());
}

// ---- stopping ----

TEST(services_run_until_the_stop_is_requested) {
    Journal journal;
    Flag up;
    Service last{"b", &journal, [&]() -> Outcome {
                     up.raise();
                     return {};
                 }};
    const roles::App app = app_of(resource(journal, "db"), make<int>().from_value(1),
                                  service_role(journal, "a", {str("db"), key_of<int>()}), service_of(last));
    Background launch(app, {":a", ":b"});
    REQUIRE(up.await());
    // the application does not end by itself
    CHECK(launch.still_running());
    want_events(journal, {"open db", "start a()", "start b()"});
    launch.request_stop();
    const Launched launched = launch.wait();
    // a requested stop is not a failure
    CHECK(launched.ok());
    want_events(journal, {"open db", "start a()", "start b()", "stop b", "stop a", "close db"});
    CHECK(contains(launched.log, "msg=\"Waiting for termination...\""));
    CHECK(contains(launched.log, "level=WARN msg=\"Termination requested\""));
}

// Upstream "Roles have access to AppShutdownInitiator": a component ends the application.
TEST(shutdown_initiator) {
    const std::string died = "the listener died";
    for (const std::optional<std::string>& cause : {std::optional<std::string>(), std::optional<std::string>(died)}) {
        Journal journal;
        Journal* events = &journal;
        // the thread of the service, which outlives the launch and ends with this block
        std::optional<std::jthread> worker;
        auto self_stopping = [&worker, events, cause](roles::ShutdownInitiator shutdown) {
            auto on_start = [&worker, shutdown, cause]() -> Outcome {
                worker.emplace([shutdown, cause] {
                    cause.has_value() ? shutdown.initiate(*cause) : shutdown.initiate();
                    shutdown.initiate("only the first call counts");
                });
                return {};
            };
            return Service{"s", events, on_start};
        };
        roles::App app = app_of(make<Service>().from(self_stopping), roles::service<Service>(descriptor("s")),
                                resource(journal, "r"));
        app.required_roles = {cli::RoleArgs{"s", {}}};
        Background launch(app, {});
        const Launched launched = launch.wait();
        if (cause.has_value()) {
            CHECK_EQ(launched.error(), died);
        } else {
            CHECK(launched.ok());
        }
        want_events(journal, {"start s()", "stop s"});
        CHECK(contains(launched.log, "msg=\"Shutdown initiated by the application\""));
    }

    // asked for by a task: the services still start, and are stopped at once
    Journal journal;
    Journal* events = &journal;
    auto asking = [events](roles::ShutdownInitiator shutdown) {
        auto run = [shutdown](const cli::EntrypointArgs&) -> Outcome {
            shutdown.initiate();
            return {};
        };
        return Task{"t", events, run};
    };
    roles::App app = app_of(make<Task>().from(asking), roles::task<Task>(descriptor("t")), service_role(journal, "s"));
    {
        Background launch(app, {":s", ":t"});
        CHECK(launch.wait().ok());
    }
    want_events(journal, {"task t()", "start s()", "stop s"});

    // with a cause and no services, the cause is the result
    auto giving_up = [events](roles::ShutdownInitiator shutdown) {
        auto run = [shutdown](const cli::EntrypointArgs&) -> Outcome {
            shutdown.initiate("the listener died");
            return {};
        };
        return Task{"t", events, run};
    };
    app = app_of(make<Task>().from(giving_up), roles::task<Task>(descriptor("t")));
    Background launch(app, {":t"});
    CHECK_EQ(launch.wait().error(), died);
}

TEST(interrupted_before_the_work_is_done) {
    // the stop is requested while a task runs: the next task does not start, and that is a failure
    {
        Journal journal;
        std::stop_source stop;
        Task first{"first", &journal, [&](const cli::EntrypointArgs&) -> Outcome {
                       stop.request_stop();
                       return {};
                   }};
        auto made = functoid([first] { return first; }).add_dependencies({str("r")});
        const roles::App app =
            app_of(resource(journal, "r"), make<Task>().named("first").from(made),
                   roles::task<Task>(descriptor("first")).named("first"), task_role(journal, "second"),
                   service_role(journal, "svc"));
        std::ostringstream out;
        std::ostringstream log;
        const auto outcome = app.run({":first", ":second", ":svc"}, stop.get_token(), roles::RunOptions{out, log});
        REQUIRE(!outcome.has_value());
        CHECK_EQ(outcome.error().to_string(), "interrupted before the task :second");
        want_events(journal, {"open r", "task first()", "close r"});
    }

    // the stop is requested while the services start: the rest does not start, what runs is
    // stopped, and that is the normal end
    {
        Journal journal;
        std::stop_source stop;
        const Service stopper{"s1", &journal, [&]() -> Outcome {
                                  stop.request_stop();
                                  return {};
                              }};
        const roles::App app = app_of(service_of(stopper), service_role(journal, "s2"));
        std::ostringstream out;
        std::ostringstream log;
        const auto outcome = app.run({":s1", ":s2"}, stop.get_token(), roles::RunOptions{out, log});
        CHECK(outcome.has_value());
        want_events(journal, {"start s1()", "stop s1"});
        CHECK(contains(log.str(), "level=WARN msg=\"Termination requested\""));
    }

    // a stop that was requested already: nothing is constructed
    {
        Journal journal;
        std::stop_source stop;
        stop.request_stop();
        const roles::App app = app_of(resource(journal, "r"), task_role(journal, "t", {str("r")}));
        std::ostringstream out;
        std::ostringstream log;
        const auto outcome = app.run({":t"}, stop.get_token(), roles::RunOptions{out, log});
        REQUIRE(!outcome.has_value());
        CHECK_EQ(outcome.error().to_string(), "interrupted before anything was constructed");
        want_events(journal, {});
        CHECK(!contains(log.str(), "Application finished"));
    }
}

// ---- failures ----

TEST(failures) {
    // a task fails: later tasks and the services do not start, what was acquired is released
    Journal journal;
    roles::App app = app_of(resource(journal, "r"), task_role(journal, "t1", {str("r")}), failing_task(journal, "bad"),
                            task_role(journal, "t3"), service_role(journal, "s"));
    Launched launched = want_error(app, {":t1", ":bad", ":t3", ":s"}, {"the task :bad failed: boom"});
    // the cause is not lost
    const Failure* failure = launched.outcome.error().cause<Failure>();
    REQUIRE(failure != nullptr);
    REQUIRE(std::any_cast<std::string>(&failure->error) != nullptr);
    CHECK_EQ(*std::any_cast<std::string>(&failure->error), boom);
    want_events(journal, {"open r", "task t1()", "task bad()", "close r"});

    // a service fails to start: those that run are stopped, in reverse
    journal.clear();
    app = app_of(resource(journal, "r"), service_role(journal, "s1", {str("r")}), service_role(journal, "s2"),
                 service_of(Service{"bad", &journal, &fail}), service_role(journal, "s4"));
    want_error(app, {":s1", ":s2", ":bad", ":s4"}, {"the service :bad failed to start: boom"});
    want_events(journal, {"open r", "start s1()", "start s2()", "start bad()", "stop s2", "stop s1", "close r"});

    // a service fails to stop: the others are stopped all the same, and every failure is reported
    journal.clear();
    app = app_of(resource(journal, "r"), service_of(Service{"s1", &journal, {}, &fail}),
                 service_role(journal, "s2", {str("r")}), service_of(Service{"s3", &journal, {}, &throws}));
    launched = want_error(app, {":s1", ":s2", ":s3"},
                          {"the service :s3 failed to stop: oops", "the service :s1 failed to stop: boom"});
    want_events(journal,
                {"open r", "start s1()", "start s2()", "start s3()", "stop s3", "stop s2", "stop s1", "close r"});
    // every failure is a part of the error, in the order in which the services were stopped; what
    // was thrown is reported as what it is
    REQUIRE_EQ(launched.outcome.error().parts.size(), std::size_t{2});
    CHECK_EQ(launched.error(), "the service :s3 failed to stop: oops\nthe service :s1 failed to stop: boom");
    const Failure* of_s3 = std::get_if<Failure>(&launched.outcome.error().parts[0].cause);
    const Failure* of_s1 = std::get_if<Failure>(&launched.outcome.error().parts[1].cause);
    REQUIRE(of_s3 != nullptr && of_s1 != nullptr);
    CHECK_EQ(thrown(of_s3->exception), "runtime_error: oops");
    CHECK_EQ(thrown(of_s1->exception), "no exception");
    // the log tells which services stopped and which did not
    for (const std::string_view line : {"level=ERROR msg=\"Role failed to stop\" role=s3 error=oops",
                                        "level=INFO msg=\"Role stopped\" role=s2",
                                        "level=ERROR msg=\"Role failed to stop\" role=s1 error=boom"}) {
        CHECK(contains(launched.log, line));
    }
    CHECK(!contains(launched.log, "msg=\"Role stopped\" role=s1"));
    CHECK(!contains(launched.log, "msg=\"Role stopped\" role=s3"));

    // a role throws when it starts
    journal.clear();
    Journal* events = &journal;
    auto throwing = functoid([events] {
                        auto run = [](const cli::EntrypointArgs&) -> Outcome { throw std::runtime_error("in a task"); };
                        return Task{"t", events, run};
                    }).add_dependencies({str("r")});
    app = app_of(resource(journal, "r"), make<Task>().named("t").from(throwing),
                 roles::task<Task>(descriptor("t")).named("t"), service_role(journal, "s1"),
                 service_of(Service{"s2", &journal, &throws}));
    launched = want_error(app, {":t"}, {"the task :t failed: in a task"});
    failure = launched.outcome.error().cause<Failure>();
    REQUIRE(failure != nullptr);
    CHECK_EQ(thrown(failure->exception), "runtime_error: in a task");
    want_error(app, {":s1", ":s2"}, {"the service :s2 failed to start: oops"});
    want_events(journal, {"open r", "task t()", "close r", "start s1()", "start s2()", "stop s1"});

    // a service that has nothing to stop returns nothing to stop it with
    journal.clear();
    app = app_of(make<NothingToStop>().from_value(NothingToStop{&journal}),
                 roles::service<NothingToStop>(descriptor("n")), service_role(journal, "s"));
    launched = must_run(app, {":s", ":n"});
    want_events(journal, {"start s()", "start n", "stop s"});
    CHECK(!contains(launched.log, "msg=\"Role stopped\" role=n"));

    // a release fails: reported together with what else went wrong
    journal.clear();
    auto leaky = [] {
        return Resource<std::string>{"leaky", [](std::string&) { throw std::runtime_error("cannot close"); }};
    };
    app = app_of(make<std::string>().named("leaky").from(leaky), task_role(journal, "ok", {str("leaky")}),
                 failing_task(journal, "bad"));
    launched = want_error(app, {":ok"}, {"release of std::string@leaky: cannot close"});
    CHECK(launched.outcome.error().cause<ReleaseError>() != nullptr);
    want_error(app, {":ok", ":bad"}, {"the task :bad failed: boom", "cannot close"});

    // a constructor fails, and a plan that cannot be made
    journal.clear();
    auto refusing = functoid([]() -> std::expected<int, std::string> {
                        return std::unexpected(boom);
                    }).add_dependencies({str("r")});
    app = app_of(resource(journal, "r"), make<int>().from(refusing), task_role(journal, "needs-int", {key_of<int>()}),
                 task_role(journal, "needs-nothing-bound", {key_of<bool>()}));
    launched = want_error(app, {":needs-int"}, {"cannot make int", "boom"});
    CHECK(launched.outcome.error().cause<ProvisioningError>() != nullptr);
    want_events(journal, {"open r", "close r"});
    launched = want_error(app, {":needs-nothing-bound"}, {"missing binding: bool"});
    CHECK(launched.outcome.error().cause<PlanningError>() != nullptr);
    want_events(journal, {"open r", "close r"});
}

// ---- bundled roles ----

// Upstream "run every custom task exactly once with shared arguments via all-tasks" and "start and
// stop every custom service exactly once with shared arguments via all-roles".
TEST(run_all) {
    Journal journal;
    const roles::App app =
        app_of(roles::bundled(), task_role(journal, "run-all-task-a"), service_role(journal, "run-all-service-a"),
               task_role(journal, "run-all-task-b"), service_role(journal, "run-all-service-b"));
    must_run(app, {":all-tasks", "x", "y"});
    want_events(journal, {"task run-all-task-a(x,y)", "task run-all-task-b(x,y)"});

    journal.clear();
    must_run(app, {":all-roles", "x"});
    want_events(journal, {"start run-all-service-a(x)", "start run-all-service-b(x)", "stop run-all-service-b",
                          "stop run-all-service-a"});

    // a service without anything to stop it with among them
    const roles::App quiet = app_of(roles::bundled(), service_role(journal, "s"),
                                    make<NothingToStop>().from_value(NothingToStop{&journal}),
                                    roles::service<NothingToStop>(descriptor("n")));
    journal.clear();
    must_run(quiet, {":all-roles"});
    want_events(journal, {"start s()", "start n", "stop s"});

    // both, and a role that is named as well runs twice
    journal.clear();
    must_run(app, {":all-roles", ":run-all-task-b", "own", ":all-tasks", "shared"});
    want_events(journal, {"task run-all-task-b(own)", "task run-all-task-a(shared)", "task run-all-task-b(shared)",
                          "start run-all-service-a()", "start run-all-service-b()", "stop run-all-service-b",
                          "stop run-all-service-a"});

    // options are not passed on: the bundled roles declare none
    want_error(app, {":all-tasks", "-f"}, {"the arguments of the role :all-tasks: unknown option \"f\""});
}

TEST(run_all_with_conditions_and_failures) {
    // a role with several conditional bindings runs once; a role that does not exist under the
    // activation is left out
    Journal journal;
    const roles::Descriptor variants = descriptor("variants");
    roles::App app = app_of(
        roles::bundled(), make<Task>().named("v").from_value(Task{"default", &journal}),
        make<Task>().named("v").tagged(Repo::prod).from_value(Task{"prod", &journal}),
        roles::task<Task>(variants).named("v"),
        make<Task>().named("d").tagged(Repo::dummy).from_value(Task{"dummy-only", &journal}),
        roles::task<Task>(descriptor("dummy-only")).named("d"), task_role(journal, "plain"));
    must_run(app, {"-u", "repo:prod", ":all-tasks"});
    want_events(journal, {"task prod()", "task plain()"});
    journal.clear();
    must_run(app, {"-u", "repo:dummy", ":all-tasks"});
    want_events(journal, {"task default()", "task dummy-only()", "task plain()"});
    // with the axis open it cannot be said which roles there are
    want_error(app, {":all-tasks"}, {"condition on an unset axis", "axis without a choice: repo"});

    // a task of the lot fails: the rest does not run
    journal.clear();
    app = app_of(roles::bundled(), task_role(journal, "a"), failing_task(journal, "b"), task_role(journal, "c"));
    const Launched launched = want_error(app, {":all-tasks"}, {"the task :all-tasks failed: task :b: boom"});
    const Failure* failure = launched.outcome.error().cause<Failure>();
    REQUIRE(failure != nullptr);
    REQUIRE(std::any_cast<std::string>(&failure->error) != nullptr);
    CHECK_EQ(*std::any_cast<std::string>(&failure->error), boom);
    want_events(journal, {"task a()", "task b()"});

    // a service of the lot fails to start: those that run are stopped; one fails to stop: reported
    journal.clear();
    app = app_of(roles::bundled(), service_role(journal, "a"),
                 service_of(Service{"b", &journal, {}, []() -> Outcome { return std::unexpected("stuck"); }}),
                 service_of(Service{"c", &journal, &fail}), service_role(journal, "d"));
    want_error(app, {":all-roles"}, {"the service :all-roles failed to start: service :c: boom", "service :b: stuck"});
    want_events(journal, {"start a()", "start b()", "start c()", "stop b", "stop a"});
}

TEST(help) {
    Journal journal;
    roles::App app = app_of(
        roles::bundled(), task_role(journal, "seed"), make<Service>().named("api").from_value(Service{"api", &journal}),
        roles::service<Service>(roles::Descriptor{.id = "api",
                                                  .doc = "serve the API",
                                                  .notes = "Notes:\n\n  * listens on all interfaces by default"})
            .named("api"),
        make<int>().tagged(Repo::prod, World::mock).from_value(1));
    app.name = "shop";
    app.version = "1.2";
    app.options = cli::options(cli::arg("tenant", "t", "the tenant to serve", "<name>"));
    const Launched launched = must_run(app, {":help"});
    // the text has lines that consist of blanks, as that of the distage role launcher has
    const std::string want =
        "shop 1.2\n"
        "\n"
        "General commandline format:\n"
        "\n"
        "  * shop [launcher options] [:role-name [role options] -- <role-args>]\n"
        "\n"
        "  Options:\n"
        "  \n"
        "    -ll {trace|debug|info|warn|error|critical}, --log-level-root={trace|debug|info|warn|error|critical}\n"
        "        root log level\n"
        "    \n"
        "    -lf {text|json}, --log-format={text|json}\n"
        "        log format\n"
        "    \n"
        "    -u <axis>:<choice>, --use=<axis>:<choice>\n"
        "        activate a choice on functionality axis\n"
        "    \n"
        "    -t <name>, --tenant=<name>\n"
        "        the tenant to serve\n"
        "\n"
        "Notes:\n"
        "\n"
        "  * Example:\n"
        "\n"
        "    shop :help :my-role -- my-role-arg :role2\n"
        "\n"
        "Available functionality choices:\n"
        "\n"
        "  - repo: prod, dummy\n"
        "  - world: real, mock\n"
        "\n"
        ":all-roles <args>\n"
        "\n"
        "  run all services of the application (but not the bundled ones), each with these arguments\n"
        "\n"
        ":all-tasks <args>\n"
        "\n"
        "  run all tasks of the application (but not the bundled ones), each with these arguments\n"
        "\n"
        ":api\n"
        "\n"
        "  serve the API\n"
        "\n"
        "  Notes:\n"
        "  \n"
        "    * listens on all interfaces by default\n"
        "\n"
        ":help\n"
        "\n"
        "  show commandline help\n"
        "\n"
        ":seed [options] <args>\n"
        "\n"
        "  the role seed\n"
        "\n"
        "  Options:\n"
        "  \n"
        "    -p <n>, --port=<n>\n"
        "        the port\n"
        "    \n"
        "    -f, -force\n"
        "        do it anyway\n"
        "\n";
    CHECK_EQ(launched.out, want);
    want_events(journal, {});

    // an application without a name, axes or options of its own
    const roles::App bare = app_of(roles::bundled());
    const std::string plain = must_run(bare, {":help"}).out;
    CHECK(plain.starts_with("role application launcher\n\nGeneral commandline format:\n\n"
                            "  * launcher [launcher options]"));
    CHECK(!contains(plain, "Available functionality choices"));
    CHECK(!contains(plain, "tenant"));
}

// The bundled roles are not roles of the application, and they are there only when declared.
TEST(bundled_roles_are_opt_in) {
    Journal journal;
    Journal* events = &journal;
    const roles::App app = app_of(task_role(journal, "t"));
    want_error(app, {":help"}, {"unknown roles: help", "[ ] t, task"});

    roles::Info info;
    const roles::App with_info = app_of(roles::bundled(), make<Task>().from([&info, events](const roles::Info& given) {
                                            info = given;
                                            return Task{"i", events};
                                        }),
                                        roles::task<Task>(descriptor("i")));
    must_run(with_info, {":i"});
    std::vector<std::string> bundled;
    for (const roles::Role& role : info.available) {
        if (role.bundled()) {
            bundled.push_back(role.descriptor().id);
        }
    }
    CHECK_EQ(joined(bundled, " "), "all-roles all-tasks help");
    CHECK_EQ(info.available.size(), std::size_t{4});
}

// A role over a component of the launcher is a bundled role under whatever name an application
// declares it: it is not among the tasks that ":all-tasks" runs, itself least of all.
TEST(a_bundled_role_under_another_name) {
    Journal journal;
    const roles::App app =
        app_of(roles::task<roles::Help>(roles::Descriptor{.id = "usage"}),
               roles::task<roles::RunAllTasks>(roles::Descriptor{.id = "everything", .free_args = true}),
               task_role(journal, "t"));
    const Launched launched = must_run(app, {":everything", "x", ":usage"});
    want_events(journal, {"task t(x)"});
    CHECK(launched.out.starts_with("role application launcher\n"));
    CHECK(contains(launched.out, ":usage\n"));
    CHECK(contains(launched.out, ":everything <args>\n"));
    CHECK(app.check(roles::CheckConfig{}).ok());
}

// A test replaces the component of a role as it replaces any binding. The role stays a role: it
// is declared beside the module, not on the binding.
TEST(overriding_a_role) {
    Journal journal;
    const roles::App base = app_of(task_role(journal, "t"), service_role(journal, "s"));
    roles::App app = base;
    app.module = base.module.overridden_by(module(make<Task>().named("t").from_value(Task{"fake", &journal})));
    must_run(app, {":t"});
    want_events(journal, {"task fake()"});
    // the original is untouched
    journal.clear();
    must_run(base, {":t"});
    want_events(journal, {"task t()"});
}

// Running an application does not change it: the same value runs again, also at the same time.
TEST(an_app_is_a_value) {
    constexpr int launches = 16;
    constexpr int kinds = 4;
    std::mutex mutex;
    std::map<std::string, int> count;
    Journal journal;
    Journal* events = &journal;
    auto counting = [&mutex, &count, events](const cli::RoleAppArgs& args) {
        const std::size_t named = args.roles.size();
        auto run = [&mutex, &count, named](const cli::EntrypointArgs& own) -> Outcome {
            const std::lock_guard lock(mutex);
            ++count[joined(own.free_args, "") + "/" + std::to_string(named)];
            return {};
        };
        return Task{"c", events, run};
    };
    const roles::App app = app_of(make<Task>().from(counting), roles::task<Task>(descriptor("c")));
    std::vector<std::string> errors(launches);
    {
        std::vector<std::jthread> threads;
        for (int i = 0; i < launches; ++i) {
            threads.emplace_back([&app, &errors, i] {
                std::ostringstream out;
                std::ostringstream log;
                const roles::RunOptions options{out, log};
                const auto outcome = app.run({":c", std::to_string(i % kinds)}, std::stop_token(), options);
                errors[static_cast<std::size_t>(i)] = outcome.has_value() ? "" : outcome.error().to_string();
            });
        }
    }
    for (const std::string& error : errors) {
        CHECK_EQ(error, "");
    }
    CHECK(count == (std::map<std::string, int>{{"0/1", 4}, {"1/1", 4}, {"2/1", 4}, {"3/1", 4}}));
}

// ---- without a counterpart in Gore ----

// A role that is declared and whose component nothing binds is a hole that planning reports: for
// the role itself, and for the set of all tasks that would silently lack it.
TEST(a_role_without_a_component) {
    Journal journal;
    const roles::App app = app_of(roles::bundled(), task_role(journal, "bound"),
                                  roles::task<Task>(descriptor("unbound")).named("u"));
    want_error(app, {":unbound"}, {"missing binding: fixtures::Task@u"});
    want_error(app, {":all-tasks"},
               {"missing binding: fixtures::Task@u", "dicxx::Set<dicxx::roles::detail::TaskEntry>"});
    must_run(app, {":bound"});
    want_events(journal, {"task bound()"});
    CHECK(!app.check(roles::CheckConfig{}).ok());
    CHECK(app.check(roles::CheckConfig{.roles = "bound help"}).ok());
}

// The request to stop is a component too: a task that takes long asks it between its steps.
TEST(the_stop_token_is_a_component) {
    Journal journal;
    Journal* events = &journal;
    std::stop_source stop;
    auto patient = [events](std::stop_token asked) {
        auto run = [asked, events](const cli::EntrypointArgs&) -> Outcome {
            events->add(asked.stop_requested() ? "asked to stop" : "not asked");
            return {};
        };
        return Task{"patient", events, run};
    };
    const roles::App app = app_of(make<Task>().from(patient), roles::task<Task>(descriptor("patient")));
    std::ostringstream out;
    std::ostringstream log;
    CHECK(app.run({":patient"}, stop.get_token(), roles::RunOptions{out, log}).has_value());
    want_events(journal, {"task patient()", "not asked"});
}

// What stops a service is a function that returns nothing or an error; what it throws is an error
// too, and it runs once.
TEST(stop) {
    int calls = 0;
    roles::Stop plain([&] { ++calls; });
    CHECK(static_cast<bool>(plain));
    CHECK(plain().has_value());
    CHECK(plain().has_value());
    CHECK_EQ(calls, 1);
    CHECK(!static_cast<bool>(plain));

    roles::Stop nothing;
    CHECK(!static_cast<bool>(nothing));
    CHECK(nothing().has_value());

    roles::Stop failing([]() -> std::expected<void, std::string> { return std::unexpected("stuck"); });
    const auto failed = failing();
    REQUIRE(!failed.has_value());
    CHECK_EQ(failed.error().message, "stuck");

    roles::Stop throwing([] { throw std::runtime_error("oops"); });
    const auto threw = throwing();
    REQUIRE(!threw.has_value());
    CHECK_EQ(threw.error().message, "oops");
    CHECK_EQ(thrown(threw.error().exception), "runtime_error: oops");

    // an error of any type that a provider may return
    roles::Stop coded([]() -> std::expected<void, std::errc> { return std::unexpected(std::errc::timed_out); });
    const auto timed_out = coded();
    REQUIRE(!timed_out.has_value());
    CHECK_EQ(timed_out.error().message, "std::errc::timed_out");
}

// A ShutdownInitiator that no launcher made remembers that it was asked: enough to test a role
// by itself.
TEST(a_shutdown_initiator_of_its_own) {
    const roles::ShutdownInitiator shutdown;
    const roles::ShutdownInitiator copy = shutdown;
    CHECK(!shutdown.initiated());
    copy.initiate("done");
    CHECK(shutdown.initiated());
}

TEST(log_levels_and_formats) {
    for (const auto& [word, level] : std::map<std::string, roles::Level>{{"trace", roles::Level::trace},
                                                                         {"Debug", roles::Level::debug},
                                                                         {"INFO", roles::Level::info},
                                                                         {"warn", roles::Level::warn},
                                                                         {"error", roles::Level::error},
                                                                         {"critical", roles::Level::critical}}) {
        CHECK(roles::parse_level(word) == level);
    }
    CHECK_EQ(roles::parse_level("warning").error(),
             "unknown log level \"warning\" (levels: trace, debug, info, warn, error, critical)");
    CHECK(roles::parse_format("Json") == roles::Format::json);
    CHECK(roles::parse_format("text") == roles::Format::text);
    CHECK_EQ(roles::parse_format("").error(), "unknown log format \"\" (formats: text, json)");

    std::ostringstream text;
    const roles::Logger plain(text, roles::Level::warn, roles::Format::text);
    plain.info("not written");
    const std::vector<std::string> list{"x", "y z"};
    plain.warn("two words", {{"key", "a=b"}, {"list", list}, {"n", -3}, {"line", "a\nb"}});
    CHECK(!contains(text.str(), "not written"));
    CHECK(text.str().ends_with(" level=WARN msg=\"two words\" key=\"a=b\" list=\"[x y z]\" n=-3 line=\"a\\nb\"\n"));
    CHECK(plain.enabled(roles::Level::critical));
    CHECK(!plain.enabled(roles::Level::info));

    std::ostringstream structured;
    const roles::Logger json_logger(structured, roles::Level::trace, roles::Format::json);
    json_logger.trace("quote \" and \\ and \t tab", {{"list", list}, {"n", 7}});
    CHECK(structured.str().ends_with(",\"level\":\"TRACE\",\"msg\":\"quote \\\" and \\\\ and \\t tab\","
                                     "\"list\":[\"x\",\"y z\"],\"n\":7}\n"));
    CHECK(json::parse_object(structured.str().substr(0, structured.str().size() - 1)).has_value());
}
