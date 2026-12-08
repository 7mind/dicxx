// The check of a role application: every selected role under every permitted activation, without
// running anything, at run time and during constant evaluation.
//
// After roles/check_test.go and roles/example_check_test.go of Gore (github.com/7mind/gore, MIT
// licence, Copyright (c) 2026 Septimal Mind) at revision 742f5dd. The name of every case is that of
// the Go test it ports; the cases at the end have no counterpart there.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <map>
#include <string>
#include <vector>

#include "dicxx/roles/roles.hpp"

#include "roles/fixtures.hpp"

namespace {

using namespace fixtures;

// checked_app has a defect that shows only with the production repository: nothing binds the DSN.
roles::App checked_app(Journal& journal) {
    Journal* events = &journal;
    roles::App app = app_of(roles::bundled(),
                            make<std::string>()
                                .named("repo")
                                .tagged(Repo::prod)
                                .from([events](const std::string& dsn) {
                                    events->add("constructed the repository");
                                    return "postgres at " + dsn;
                                })
                                .annotate_arg(0, "dsn"),
                            make<std::string>().named("repo").tagged(Repo::dummy).from_value("memory"),
                            make<std::string>().named("world").tagged(World::real).from_value("internet"),
                            make<std::string>().named("world").tagged(World::mock).from_value("fake"),
                            service_role(journal, "api", {str("repo")}), task_role(journal, "report", {str("world")}),
                            task_role(journal, "plain"));
    app.name = "checked";
    return app;
}

// ---- an application that the compiler can build: its check runs in a static_assert ----

namespace wired {

struct Dsn {
    std::string value;
};
struct Repository {
    explicit Repository(const Dsn& dsn) : dsn(dsn.value) {}
    std::string dsn;
};
struct Memory {};
struct Orders {
    virtual ~Orders() = default;
};
struct StoredOrders : Orders {
    explicit StoredOrders(Repository&) {}
};
struct KeptOrders : Orders {
    explicit KeptOrders(Memory&) {}
};
// Summary is a task that needs the orders, whose production form needs a DSN that nothing binds.
struct Summary {
    explicit Summary(Orders&) {}
    void start(const cli::EntrypointArgs&) {}
};
// Ping is a task that needs nothing.
struct Ping {
    void start(const cli::EntrypointArgs&) {}
};

constexpr roles::App app() {
    return roles::App{
        .module = module(make<Orders>().tagged(Repo::prod).from<StoredOrders>(),
                         make<Orders>().tagged(Repo::dummy).from<KeptOrders>(), make<Repository>(), make<Memory>(),
                         make<Summary>(), make<Ping>()),
        .roles = roles::Roles(roles::task<Summary>(roles::Descriptor{.id = "summary"}),
                              roles::task<Ping>(roles::Descriptor{.id = "ping"}), roles::bundled()),
    };
}

#if DICXX_DEFINE_STATIC
// the hole is found by the compiler, with the path from the role to what is missing
constexpr StaticReport everything = roles::check_static(app, roles::CheckConfig{});
static_assert(!everything.ok);

// a selection of roles, an exclusion as text and an exclusion as choices each leave the hole out
static_assert(roles::check_static(app, roles::CheckConfig{.roles = "ping help"}).ok);
static_assert(roles::check_static(app, roles::CheckConfig{.exclude_activations = "repo:prod"}).ok);
static_assert(roles::check_static(app, roles::CheckConfig{.options = Verification().exclude(Repo::prod)}).ok);
static_assert(roles::check_static(app, roles::CheckConfig{.options = Verification().provided<Dsn>()}).ok);
// the application itself is checked too, not only the function that builds it
static_assert(roles::check_static(app(), roles::CheckConfig{.roles = "ping"}).ok);
// what cannot be understood is not a success
static_assert(!roles::check_static(app, roles::CheckConfig{.roles = "nope"}).ok);
static_assert(!roles::check_static(app, roles::CheckConfig{.roles = "* ping"}).ok);
constexpr StaticReport misunderstood =
    roles::check_static(app, roles::CheckConfig{.exclude_activations = " mode:test | repo:prod"});
static_assert(!misunderstood.ok);
static_assert(!roles::check_static(app, roles::CheckConfig{.exclude_activations = "repo:prod | repo:dummy"}).ok);
#else
// check_static keeps its report in static storage, which the frontend without static reflection
// cannot: the check itself runs during constant evaluation all the same, with the same answers
static_assert(!app().check(roles::CheckConfig{}).ok());
static_assert(app().check(roles::CheckConfig{.roles = "ping help"}).ok());
static_assert(app().check(roles::CheckConfig{.exclude_activations = "repo:prod"}).ok());
static_assert(app().check(roles::CheckConfig{.options = Verification().exclude(Repo::prod)}).ok());
static_assert(app().check(roles::CheckConfig{.options = Verification().provided<Dsn>()}).ok());
static_assert(!app().check(roles::CheckConfig{.roles = "nope"}).ok());
static_assert(!app().check(roles::CheckConfig{.roles = "* ping"}).ok());
static_assert(!app().check(roles::CheckConfig{.exclude_activations = " mode:test | repo:prod"}).ok());
static_assert(!app().check(roles::CheckConfig{.exclude_activations = "repo:prod | repo:dummy"}).ok());
#endif

}  // namespace wired

// docs/roles.md has functions return the descriptors of roles and never names one as a const
// local: GCC 16.2 refuses, during constant evaluation, a const local aggregate that holds a short
// std::string (probes/const_aggregate_string.cpp).

}  // namespace

// The counterpart of upstream PlanCheck: every role under every activation, without running
// anything.
TEST(check) {
    Journal journal;
    const roles::App app = checked_app(journal);

    const Report report = app.check(roles::CheckConfig{});
    CHECK(!report.ok());
    CHECK(report.ran());
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    const VerificationFailure& failure = report.failures[0];
    CHECK(failure.issue.kind == IssueKind::missing_binding);
    CHECK(failure.issue.key == str("dsn"));
    CHECK_EQ(failure.under.to_string(), "repo:prod");
    CHECK(contains(failure.counterexample.to_string(), "repo:prod"));
    // the path starts at the role of the application that needs the key, not at a bundled role
    // that reaches it through the set of all services
    CHECK(failure.issue.path == (std::vector<Key>{key_of<Service>("api"), str("repo"), str("dsn")}));
    CHECK(contains(report.to_string(), "missing binding: std::string@dsn"));

    const std::map<std::string, roles::CheckConfig> passing = {
        {"the defective choice excluded", {.exclude_activations = "repo:prod"}},
        {"with empty parts and blanks", {.exclude_activations = " | repo:prod |  | world:mock repo:dummy | "}},
        {"only roles without the defect", {.roles = "report plain help"}},
        {"role names with their colons", {.roles = ":report :plain"}},
        {"all roles but the defective ones", {.roles = "* -api -all-roles"}},
        {"the DSN comes from outside", {.options = Verification().provided(str("dsn"))}},
        {"the defective choice excluded as a choice", {.options = Verification().exclude(Repo::prod)}},
        {"an asterisk and an exclusion",
         {.roles = "*", .exclude_activations = "repo:prod world:real | repo:prod world:mock"}},
        {"several blanks between the names", {.roles = "  report    plain  "}},
    };
    for (const auto& [name, config] : passing) {
        const Report passed = app.check(config);
        if (!CHECK(passed.ok())) {
            std::fprintf(stderr, "    %s:\n%s\n", name.c_str(), passed.to_string().c_str());
        }
    }

    // an exclusion of several choices forbids their combination only
    const Report narrow = app.check(roles::CheckConfig{.exclude_activations = "repo:prod world:mock"});
    CHECK(!narrow.ok());
    REQUIRE_EQ(narrow.failures.size(), std::size_t{1});
    CHECK_EQ(narrow.failures[0].counterexample.to_string(), "repo:prod, world:real");
    // a set of all services is a way to the defect too
    const Report through_the_set = app.check(roles::CheckConfig{.roles = "all-roles"});
    CHECK(!through_the_set.ok());
    REQUIRE_EQ(through_the_set.failures.size(), std::size_t{1});
    CHECK(through_the_set.failures[0].issue.key == str("dsn"));
    CHECK(through_the_set.failures[0].issue.path.front() == key_of<roles::RunAllRoles>());
    // nothing was constructed and no role ran
    want_events(journal, {});
}

TEST(check_refuses_what_it_cannot_understand) {
    Journal journal;
    const roles::App app = checked_app(journal);
    const std::map<std::string, roles::CheckConfig> refused = {
        {"unknown roles in the selection \"nope report nix\": nope, nix", {.roles = "nope report nix"}},
        {"unknown roles in the selection \"* -nope\": nope", {.roles = "* -nope"}},
        {"invalid role selection \"* report\"; the syntax is \"*\" for all roles", {.roles = "* report"}},
        {"invalid role selection \"report -api\"", {.roles = "report -api"}},
        {"invalid role selection \"-api\"", {.roles = "-api"}},
        {"invalid role selection \"* -\"", {.roles = "* -"}},
        {"invalid role selection \"report *\"", {.roles = "report *"}},
        {"the selection \"* -api -report -plain -help -all-tasks -all-roles\" leaves no role to check",
         {.roles = "* -api -report -plain -help -all-tasks -all-roles"}},
        {"the excluded activation \"mode:test\": unknown axis \"mode\"",
         {.exclude_activations = "repo:prod | mode:test"}},
        {"the excluded activation \"repo\": invalid axis choice \"repo\"", {.exclude_activations = "repo"}},
        {"the excluded activation \"repo:staging\": unknown choice \"staging\"",
         {.exclude_activations = "repo:staging"}},
        {"the excluded activation \"repo:prod repo:dummy\": conflicting choices",
         {.exclude_activations = "repo:prod repo:dummy"}},
    };
    for (const auto& [want, config] : refused) {
        const Report report = app.check(config);
        CHECK(!report.ok());
        CHECK(!report.ran());
        REQUIRE_EQ(report.invalid_options.size(), std::size_t{1});
        if (!CHECK(contains(report.invalid_options[0], want))) {
            std::fprintf(stderr, "    want \"%s\", got:\n%s\n", want.c_str(), report.to_string().c_str());
        }
        CHECK(report.to_string().starts_with("verification did not run:"));
    }
    // the available roles are listed
    CHECK(contains(app.check(roles::CheckConfig{.roles = "nope"}).invalid_options[0],
                   "Available roles:\n"
                   "[ ] all-roles, service dicxx::roles::RunAllRoles, defined at roles/bundled.hpp:"));

    // mistakes in the declaration of roles and options
    const roles::App clash = app_of(task_role(journal, "a"), make<Task>().named("other").from_value(Task{"", &journal}),
                                    roles::task<Task>(descriptor("a")).named("other"));
    Report report = clash.check(roles::CheckConfig{});
    REQUIRE(!report.invalid_options.empty());
    CHECK(contains(report.invalid_options[0], "role name clash: \"a\""));

    roles::App with_options = app_of(task_role(journal, "a"));
    with_options.options = cli::options(cli::arg("use", "", "", ""));
    report = with_options.check(roles::CheckConfig{});
    REQUIRE(!report.invalid_options.empty());
    CHECK(contains(report.invalid_options[0],
                   "the options of the application are declared wrongly: the option name \"use\" is declared twice"));

    const roles::App none = app_of(make<int>().from_value(1));
    report = none.check(roles::CheckConfig{});
    REQUIRE(!report.invalid_options.empty());
    CHECK(contains(report.invalid_options[0], "leaves no role to check\n\nthe application declares no roles"));
    want_events(journal, {});
}

// A binding of a role that no activation ever selects fails the check, as it fails verification.
TEST(check_finds_bindings_that_are_never_used) {
    Journal journal;
    const roles::App app = app_of(make<Task>().from_value(Task{"default", &journal}),
                                  make<Task>().tagged(Repo::prod).from_value(Task{"prod", &journal}),
                                  make<Task>().tagged(Repo::dummy).from_value(Task{"dummy", &journal}),
                                  roles::task<Task>(descriptor("r")));
    Report report = app.check(roles::CheckConfig{});
    CHECK(!report.ok());
    CHECK(report.failures.empty());
    REQUIRE_EQ(report.unused.size(), std::size_t{1});
    CHECK(report.unused[0].tags().empty());
    report = app.check(roles::CheckConfig{.options = Verification().allow_unused()});
    CHECK(report.ok());
    CHECK_EQ(report.unused.size(), std::size_t{1});

    // what the launcher provides and no role uses is not such a binding
    const roles::App plain = app_of(roles::bundled(), task_role(journal, "t"), service_role(journal, "s"));
    report = plain.check(roles::CheckConfig{});
    CHECK(report.ok());
    CHECK(report.unused.empty());
    CHECK(report.examined != 0);
}

// Without static reflection an enumeration that is declared inside a function cannot be given the
// name of its axis: the function that says it has to stand in a namespace.
#if !DICXX_REFLECTION
namespace {
enum class Mail { real, none };
constexpr auto dicxx_axis(Mail) { return dicxx::AxisDeclaration<Mail>().named("mail"); }
}  // namespace
#endif

// check finds a role that cannot be assembled under some activation, without running anything.
// After ExampleApp_Check.
TEST(example_app_check) {
#if DICXX_REFLECTION
    enum class [[= dicxx::named("mail")]] Mail { real, none };
#endif
    // Mailing is a task that needs a mail server, which only one choice of an axis binds.
    struct Mailing {
        std::string smtp;
        void start(const cli::EntrypointArgs&) {}
    };
    auto mailing = [](const std::string& smtp) { return Mailing{smtp}; };
    const roles::App app = app_of(make<Mailing>().from(mailing).annotate_arg(0, "smtp"),
                                  roles::task<Mailing>(roles::Descriptor{.id = "report"}),
                                  make<std::string>().named("smtp").tagged(Mail::real).from_value("smtp.internal:25"));

    Report report = app.check(roles::CheckConfig{});
    CHECK(!report.ok());
    std::vector<std::string> lines;
    for (const VerificationFailure& failure : report.failures) {
        lines.push_back(std::string(to_string(failure.issue.kind)) + " " + failure.issue.key.to_string() + " under " +
                        failure.under.to_string());
    }
    CHECK_EQ(joined(lines, "\n"), "missing binding std::string@smtp under mail:none");

    // the application is not meant to run without mail
    report = app.check(roles::CheckConfig{.exclude_activations = "mail:none"});
    CHECK(report.ok());
}

// ---- without a counterpart in Gore ----

// The check of the compiler says what the check of the running program says.
#if DICXX_DEFINE_STATIC
TEST(the_static_check_is_the_check) {
    const Report report = wired::app().check(roles::CheckConfig{});
    CHECK(!report.ok());
    CHECK_EQ(std::string(wired::everything.message), report.to_string());
    const std::string message(wired::everything.message);
    CHECK(message.starts_with("verification failed: 1 failure, 0 unused bindings"));
    CHECK(contains(message, "missing binding: wired::Dsn") || contains(message, "::wired::Dsn"));
    CHECK(contains(message, "under: repo:prod"));
    CHECK(contains(message, "counterexample: repo:prod"));
    // a configuration that cannot be understood is refused by the compiler in the same words
    CHECK_EQ(std::string(wired::misunderstood.message),
             "verification did not run:\n    the excluded activation \"mode:test\": unknown axis \"mode\"; the "
             "application has repo:(prod|dummy)");
}
#endif

// What is verified is the union of the selected roles: the report of a selection has the failures
// of every role in it, and a role outside it is not looked at.
TEST(the_selected_roles_are_verified_together) {
    Journal journal;
    const roles::App app = app_of(task_role(journal, "a", {str("missing-a")}),
                                  task_role(journal, "b", {str("missing-b")}), task_role(journal, "c"));
    Report report = app.check(roles::CheckConfig{});
    CHECK_EQ(report.failures.size(), std::size_t{2});
    report = app.check(roles::CheckConfig{.roles = "a c"});
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK(report.failures[0].issue.key == str("missing-a"));
    CHECK(app.check(roles::CheckConfig{.roles = "c"}).ok());
    // a root that the options name is verified with the roles
    report = app.check(roles::CheckConfig{.roles = "c", .options = Verification().root(key_of<Task>("b"))});
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK(report.failures[0].issue.key == str("missing-b"));
    // the budget of the options is the budget of the verification
    report = app.check(roles::CheckConfig{.roles = "c", .options = Verification().budget(-1)});
    CHECK(!report.ran());
}
