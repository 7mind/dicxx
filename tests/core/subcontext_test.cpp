// Subcontexts: local dependencies, what a run owns and what it shares, failures of a run, nesting,
// concurrent runs, subcontexts in plans, in planning failures and in verification, and their
// definitions.
//
// A port of subcontext_test.go of Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd.
// Every case names the Go test it comes from and, where that one transcribes a test of
// SubcontextTest of distage, the name of that test.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <algorithm>
#include <any>
#include <atomic>
#include <chrono>
#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <mutex>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/subcontext_fixtures.hpp"
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using namespace fixtures;

using Lines = std::vector<std::string>;

// value_of returns the value of an outcome, or ends the test case with the rendered error.
template <class V, class E>
V value_of(std::expected<V, E> outcome, std::source_location where = std::source_location::current()) {
    if (!outcome.has_value()) {
        testing::report(where, outcome.error().to_string());
        throw testing::Abort{};
    }
    return std::move(*outcome);
}

// must_plan plans the roots without an injector.
Plan must_plan(const Module& app, const Activation& activation, const std::vector<Key>& root_keys,
               std::source_location where = std::source_location::current()) {
    return value_of(plan(app, activation, root_keys), where);
}

// plan_issues returns the issues that keep the roots from being planned.
std::vector<Issue> plan_issues(const Module& app, const Activation& activation, const std::vector<Key>& root_keys,
                               std::source_location where = std::source_location::current()) {
    const auto planned = plan(app, activation, root_keys);
    if (planned.has_value()) {
        testing::report(where, "planning succeeded:\n" + planned->to_string());
        throw testing::Abort{};
    }
    if (planned.error().issues.empty()) {
        testing::report(where, planned.error().to_string());
        throw testing::Abort{};
    }
    return planned.error().issues;
}

// must_produce plans the roots and produces the plan.
Locator must_produce(const Module& app, const Activation& activation, const std::vector<Key>& root_keys,
                     std::source_location where = std::source_location::current()) {
    const Injector injector;
    const Plan planned = value_of(injector.plan(app, activation, root_keys), where);
    return value_of(injector.produce(planned), where);
}

// Here is a subcontext together with the position of the call that names it, so that a helper
// reports a failure where the test is.
template <class T> struct Here {
    const Subcontext<T>& subcontext;
    std::source_location where;

    Here(const Subcontext<T>& s, std::source_location w = std::source_location::current()) : subcontext(s), where(w) {}
};

// run_sub runs a subcontext and returns what the run made.
template <class T, std::same_as<LocalValue>... Locals> T run_sub(Here<T> at, Locals... locals) {
    return value_of(at.subcontext.run([](const T& made) { return made; }, locals...), at.where);
}

// check_passes records a failure with the rendered report unless the verification passed.
void check_passes(const Report& report, std::source_location where = std::source_location::current()) {
    testing::check(report.ok(), report.to_string(), where);
}

// keys_text renders keys in the given order.
std::string keys_text(const std::vector<Key>& keys, std::string_view separator) {
    std::string out;
    for (const Key& key : keys) {
        if (!out.empty()) {
            out += separator;
        }
        out += key.to_string();
    }
    return out;
}

// steps_text renders the steps of a plan as "kind key|kind key".
std::string steps_text(const Plan& planned) {
    std::string out;
    for (const Step& step : planned.steps()) {
        if (!out.empty()) {
            out += '|';
        }
        out += std::string(to_string(step.kind)) + " " + step.key.to_string();
    }
    return out;
}

// only returns the single binding of a definition.
template <definition D> Binding only(const D& defined, std::source_location where = std::source_location::current()) {
    const Module one = module(defined);
    if (one.bindings().size() != 1) {
        testing::report(where, "one binding expected:\n" + one.to_string());
        throw testing::Abort{};
    }
    return one.bindings()[0];
}

// definition_errors_text renders what Module::validate reports for a definition, one error per
// line.
template <definition D> std::string definition_errors_text(const D& defined) {
    std::string out;
    for (const DefinitionError& error : module(defined).validate()) {
        out += error.to_string() + "\n";
    }
    return out;
}

// failure_text returns the words of the failure with which a run ended: the run was refused, or
// its function returned an error. For any other outcome it says which.
template <class X> std::string failure_text(const std::expected<X, RunError>& outcome) {
    if (outcome.has_value()) {
        return "the run succeeded";
    }
    const Failure* failure = std::get_if<Failure>(&outcome.error().cause);
    return failure == nullptr ? "another error: " + outcome.error().to_string() : failure->message;
}

// provisioning_error returns the error of a run that could not make a component, or ends the test
// case.
template <class X>
ProvisioningError provisioning_error(const std::expected<X, RunError>& outcome,
                                     std::source_location where = std::source_location::current()) {
    if (outcome.has_value()) {
        testing::report(where, "the run succeeded");
        throw testing::Abort{};
    }
    const ProvisioningError* error = std::get_if<ProvisioningError>(&outcome.error().cause);
    if (error == nullptr) {
        testing::report(where, "not a provisioning error: " + outcome.error().to_string());
        throw testing::Abort{};
    }
    return *error;
}

// res binds the named string key to a resource that records its acquisition and its release.
BoundDsl<std::string> res(Journal& journal, const std::string& name) {
    return make<std::string>().named(name).from_resource(
        [&journal, name] {
            journal.add("open " + name);
            return name;
        },
        [&journal](std::string& value) { journal.add("close " + value); });
}

// request binds the named string key to a resource of one run, which carries the number of the
// run.
BoundDsl<std::string> request(Journal& journal, const std::string& name) {
    return make<std::string>().named(name).from_resource(
        [&journal, name](int id) {
            std::string value = name + "#" + std::to_string(id);
            journal.add("open " + value);
            return value;
        },
        [&journal](std::string& value) { journal.add("close " + value); });
}

// Rendezvous makes a number of threads wait until all of them have arrived.
class Rendezvous {
  public:
    explicit Rendezvous(int expected) : expected_(expected) {}

    // arrive blocks until every thread has arrived and reports whether all of them did. The limit
    // only keeps a defect from showing as a test that never ends.
    bool arrive() {
        std::unique_lock lock(mutex_);
        ++arrived_;
        all_arrived_.notify_all();
        return all_arrived_.wait_for(lock, limit, [this] { return arrived_ >= expected_; });
    }

  private:
    static constexpr std::chrono::seconds limit{60};

    std::mutex mutex_;
    std::condition_variable all_arrived_;
    int expected_;
    int arrived_ = 0;
};

constexpr Module globals() { return module(make<GlobalServiceDependency>(), make<GlobalService>()); }

// ---- verification during constant evaluation ----

constexpr Module served_requests() { return module(make<LocalService>().from<LocalServiceGood>()); }

// served is a module whose subcontext gets its argument from the caller of a run.
constexpr Module served() {
    return module(globals(), make_subcontext<int>(served_requests()).extract_with(&local_sum).local<Arg>());
}
#if DICXX_DEFINE_STATIC
constexpr StaticReport served_wiring = verify_static(served, Verification().roots<Subcontext<int>>());
static_assert(served_wiring.ok, served_wiring.message);
#else
// verify_static keeps its report in static storage, which the frontend without static reflection
// cannot: the verification runs during constant evaluation all the same
static_assert(verify(served(), Verification().roots<Subcontext<int>>()).ok());
#endif

// unserved is the same module without the local dependency: nothing binds the argument, neither
// the module of the subcontext nor the module around it.
constexpr Module unserved() {
    return module(globals(), make_subcontext<int>(served_requests()).extract_with(&local_sum));
}
#if DICXX_DEFINE_STATIC
constexpr StaticReport unserved_wiring = verify_static(unserved, Verification().roots<Subcontext<int>>());
static_assert(!unserved_wiring.ok);
#else
static_assert(!verify(unserved(), Verification().roots<Subcontext<int>>()).ok());
#endif

// the_missing_argument_is_reported verifies `unserved` and tells whether the report has the one
// failure that is expected: the argument is missing, on the path through the subcontext.
constexpr bool the_missing_argument_is_reported() {
    const Report report = verify(unserved(), Verification().roots<Subcontext<int>>());
    if (report.ok() || report.incomplete || report.failures.size() != 1 || !report.unused.empty()) {
        return false;
    }
    const Issue& issue = report.failures[0].issue;
    return issue.kind == IssueKind::missing_binding && issue.key == key_of<Arg>() &&
           issue.path == std::vector<Key>{key_of<Subcontext<int>>(), key_of<LocalService>(), key_of<Arg>()};
}
static_assert(the_missing_argument_is_reported());

}  // namespace

// ---- transcribed from SubcontextTest of distage ----

// TestSubcontextLocalContexts: "support local contexts".
TEST(a_subcontext_supports_local_contexts) {
    bool outer_binding_used = false;
    const Module app = module(
        globals(),
        // this will not be used or instantiated
        make<LocalService>().from([&outer_binding_used] {
            outer_binding_used = true;
            return LocalServiceBad{};
        }),
        make_subcontext<int>(module(make<LocalService>().from<LocalServiceGood>().annotate_arg(1, "x")))
            .named("test")
            .extract_with(&local_sum)
            .local<Arg>("x"));
    const Locator context = must_produce(app, Activation(), {key_of<Subcontext<int>>("test")});
    CHECK(context.find<GlobalServiceDependency>() != nullptr);
    CHECK(context.find<GlobalService>() != nullptr);
    // the local service must not be in the outer locator
    CHECK(context.find<LocalService>() == nullptr);
    bool refused = false;
    try {
        context.get<LocalService>();
    } catch (const LookupError&) {
        refused = true;
    }
    CHECK(refused);

    Arg one{1};
    CHECK_EQ(run_sub<int>(context.get<Subcontext<int>>("test"), local("x", one)), local_sum_of(1));
    CHECK(!outer_binding_used);
    check_passes(verify(app, Verification().root(key_of<Subcontext<int>>("test"))));
}

// TestSubcontextWithoutLocalDependencies: "support incomplete dsl chains (good case, no externals)".
TEST(a_subcontext_needs_no_local_dependencies) {
    const Module app = module(
        globals(),
        make_subcontext<int>(module(make<Arg>().from_value(Arg{2}), make<LocalService>().from<LocalServiceGood>()))
            .named("test")
            .extract_with(&local_sum));
    const Locator context = must_produce(app, Activation(), {key_of<Subcontext<int>>("test")});
    CHECK_EQ(run_sub<int>(context.get<Subcontext<int>>("test")), local_sum_of(2));
}

// TestSubcontextSelfReference: "support self references".
TEST(a_component_of_a_run_starts_further_runs) {
    // the subcontext is available inside its own module; the service keeps a copy of it
    const auto recursive = make<LocalRecursive>().from([](Arg value, Subcontext<int> self) {
        return LocalRecursive{value, [self](Arg next) {
                                  return self.run([](int sum) { return sum; }, local(next))
                                      .transform_error(&RunError::to_string);
                              }};
    });
    const Module app = module(
        make_subcontext<int>(module(recursive, make<int>().from([](const LocalRecursive& service) {
                                 return service.local_sum();
                             })))
            .local<Arg>());
    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>>());
    constexpr int depth = 10;
    Arg start{depth};
    CHECK_EQ(run_sub<int>(context.get<Subcontext<int>>(), local(start)), depth * recursion_term);
}

// TestSubcontextActivationsOnSubcontexts: "support activations on subcontexts".
TEST(the_binding_of_a_subcontext_is_selected_by_the_activation) {
    constexpr int prod_term = -2;
    const Module app = module(
        globals(),
        make<LocalService>().from<LocalServiceGood>(),
        make<Arg>().from_value(Arg{1}),
        // an extraneous local dependency is ignored
        make_subcontext<int>(Module()).named("test").tagged(Repo::dummy).extract_with(&local_sum).local<bool>(),
        make_subcontext<int>(Module())
            .named("test")
            .tagged(Repo::prod)
            .extract_with([](const LocalService& service) { return service.local_sum() + prod_term; })
            .local<bool>());
    const Locator dummy = must_produce(app, Activation{Repo::dummy}, {key_of<Subcontext<int>>("test")});
    const Locator prod = must_produce(app, Activation{Repo::prod}, {key_of<Subcontext<int>>("test")});
    CHECK_EQ(run_sub<int>(dummy.get<Subcontext<int>>("test")), local_sum_of(1));
    CHECK_EQ(run_sub<int>(prod.get<Subcontext<int>>("test")), local_sum_of(1) + prod_term);
}

// TestSubcontextActivationsInSubcontexts: "support activations in subcontexts".
TEST(the_bindings_inside_a_subcontext_are_selected_by_the_activation) {
    const Module per_run = module(make<LocalService>().from<LocalServiceGood>(),
                                  make<Arg>().tagged(Repo::dummy).from_value(Arg{1}),
                                  make<Arg>().tagged(Repo::prod).from_value(Arg{-1}));
    const Module app = module(globals(), make_subcontext<int>(per_run).extract_with(&local_sum));
    const Locator dummy = must_produce(app, Activation{Repo::dummy}, roots<Subcontext<int>>());
    const Locator prod = must_produce(app, Activation{Repo::prod}, roots<Subcontext<int>>());
    CHECK_EQ(run_sub<int>(dummy.get<Subcontext<int>>()), local_sum_of(1));
    CHECK_EQ(run_sub<int>(prod.get<Subcontext<int>>()), local_sum_of(-1));

    // the choice is made where the surrounding module is planned: without it the subcontext cannot
    // be planned
    const std::vector<Issue> issues = plan_issues(app, Activation(), roots<Subcontext<int>>());
    REQUIRE_EQ(issues.size(), 1U);
    CHECK(issues[0].kind == IssueKind::conflicting_bindings);
    CHECK_EQ(issues[0].key.to_string(), "fixtures::Arg");
    CHECK_EQ(keys_text(issues[0].path, " > "), "dicxx::Subcontext<int> > fixtures::LocalService > fixtures::Arg");
    REQUIRE_EQ(issues[0].bindings.size(), 2U);
    CHECK(issues[0].bindings[0] == per_run.bindings()[1]);
    CHECK(issues[0].bindings[1] == per_run.bindings()[2]);
    check_passes(verify(app, Verification().roots<Subcontext<int>>()));
}

// TestSubcontextValueTypes: "support value types in subcontexts".
TEST(a_value_is_a_local_dependency) {
    const Module app = module(
        globals(),
        make_subcontext<int>(module(make<LocalService>()
                                        .from([](const GlobalService& main, int value) {
                                            return LocalServiceGood(main, Arg{value});
                                        })
                                        .annotate_arg(1, "arg"),
                                    make<int>().from(&local_sum)))
            .local<int>("arg"));
    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>>());
    const Subcontext<int>& sub = context.get<Subcontext<int>>();
    int plus = 1;
    int minus = -1;
    CHECK_EQ(run_sub<int>(sub, local("arg", plus)), local_sum_of(plus));
    CHECK_EQ(run_sub<int>(sub, local("arg", minus)), local_sum_of(minus));
}

// No Go test: there a local dependency is a value that the run copies, here it is the object of
// the caller, under the key of the type that the caller names.
TEST(a_local_dependency_is_the_object_of_the_caller) {
    const Module app = module(make_subcontext<int>(Module()).extract_with(&local_sum).local<LocalService>());
    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>>());
    const Subcontext<int>& sub = context.get<Subcontext<int>>();
    const GlobalServiceDependency dependency;
    const GlobalService main(dependency);
    LocalServiceGood good(main, Arg{1});
    // the key is the type that the caller names: the interface, not the class of the object
    LocalService& service = good;
    CHECK_EQ(run_sub<int>(sub, local(service)), local_sum_of(1));
    CHECK_EQ(failure_text(sub.run([](int) {}, local(good))),
             "dicxx::Subcontext<int>: fixtures::LocalServiceGood is not declared as a local dependency");

    const Module direct = module(make_subcontext<LocalService>(Module()).local<LocalService>());
    const Locator holder = must_produce(direct, Activation(), roots<Subcontext<LocalService>>());
    const auto same = holder.get<Subcontext<LocalService>>().run(
        [&service](const LocalService& made) { return &made == &service; }, local(service));
    CHECK(value_of(same));
}

// No Go test. The components of a run are those of its plan. A key that the module of the
// subcontext binds is made by every run, also when the key is declared as a local dependency and
// the caller gives an object for it: the declaration says what may be given, and the plan says
// what is used.
TEST(a_run_makes_what_its_module_binds_whatever_the_caller_gives) {
    const Module per_run = module(make<Arg>().from_value(Arg{1}), served_requests());
    const Module app = module(globals(), make_subcontext<int>(per_run).extract_with(&local_sum).local<Arg>());
    // a run makes the argument: its plan has no step that takes one from the caller
    const Plan planned = must_plan(app, Activation(), roots<Subcontext<int>>());
    const Step* subcontext = planned.step(key_of<Subcontext<int>>());
    REQUIRE(subcontext != nullptr);
    REQUIRE(subcontext->subplan.has_value());
    const Step* argument = subcontext->subplan->step(key_of<Arg>());
    REQUIRE(argument != nullptr);
    CHECK(argument->kind == StepKind::make);

    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>>());
    const Subcontext<int>& sub = context.get<Subcontext<int>>();
    CHECK_EQ(run_sub<int>(sub), local_sum_of(1));
    Arg given{5};
    CHECK_EQ(run_sub<int>(sub, local(given)), local_sum_of(1));
    check_passes(verify(app, Verification().roots<Subcontext<int>>()));
}

// ---- what a run owns and what it shares ----

// TestSubcontextRunsOwnTheirComponents, except its last step, a run after the locator was closed.
// There is no context of a run here, so the constructors record none.
TEST(a_run_owns_its_components) {
    Journal journal;
    const Module app = module(
        res(journal, "pool"),
        res(journal, "unused"),
        make_subcontext<std::string>(module(request(journal, "session").add_dependency<std::string>("pool"),
                                            request(journal, "handler").add_dependency<std::string>("session")))
            .extract_with(functoid([](const std::string& handler, const std::string& pool) {
                              return handler + "@" + pool;
                          })
                              .annotate_arg(0, "handler")
                              .annotate_arg(1, "pool"))
            .local<int>());
    Locator context = must_produce(app, Activation(), roots<Subcontext<std::string>>());
    // what the runs share is made once, with the locator; nothing of a run exists yet
    CHECK_EQ(journal.text(), "open pool");
    const Subcontext<std::string>& sub = context.get<Subcontext<std::string>>();
    constexpr int runs = 2;
    for (int id = 1; id <= runs; ++id) {
        journal.reset();
        std::string got;
        const auto ran = sub.run(
            [&](const std::string& made) {
                got = made;
                journal.add("use");
            },
            local(id));
        CHECK(ran.has_value());
        const std::string n = std::to_string(id);
        CHECK_EQ(got, "handler#" + n + "@pool");
        // constructed for the run, and released after the function in the reverse order
        CHECK_EQ(journal.text(),
                 "open session#" + n + ",open handler#" + n + ",use,close handler#" + n + ",close session#" + n);
    }

    // the error of the function comes back, after the release
    journal.reset();
    int failing = 3;
    const auto failed = sub.run(
        [](const std::string&) -> std::expected<void, std::string> { return std::unexpected("boom"); }, local(failing));
    CHECK_EQ(failure_text(failed), "boom");
    CHECK_EQ(journal.text(), "open session#3,open handler#3,close handler#3,close session#3");

    // what the function throws passes through after the release
    journal.reset();
    struct Stop {};
    int throwing = 4;
    bool passed_through = false;
    try {
        static_cast<void>(sub.run([](const std::string&) { throw Stop{}; }, local(throwing)));
    } catch (const Stop&) {
        passed_through = true;
        CHECK_EQ(journal.text(), "open session#4,open handler#4,close handler#4,close session#4");
    }
    CHECK(passed_through);

    // closing the locator releases what the runs shared
    journal.reset();
    CHECK(context.close().empty());
    CHECK_EQ(journal.text(), "close pool");
}

// The last step of TestSubcontextRunsOwnTheirComponents: closing the locator ends the subcontext.
// Gore refuses a run that comes later as it refuses any other run, for its local dependencies
// first, and then because the locator is closed. Nothing is constructed for such a run.
TEST(a_run_is_refused_after_its_locator_was_closed) {
    Journal journal;
    // The name is longer than what a string keeps in place, so that the key of the subcontext owns
    // memory: the address sanitizer then sees a run that reads a key which is gone.
    const std::string name = "a subcontext whose locator is closed before its last runs";
    const Module app = module(make_subcontext<int>(module(make<int>().from([&journal](Arg arg) {
                                  journal.add("make");
                                  return arg.value;
                              })))
                                  .named(name)
                                  .local<Arg>());
    Locator context = must_produce(app, Activation(), {key_of<Subcontext<int>>(name)});
    const Subcontext<int>& sub = context.get<Subcontext<int>>(name);
    Arg one{1};
    CHECK_EQ(run_sub<int>(sub, local(one)), one.value);
    CHECK(context.close().empty());

    journal.reset();
    bool ran = false;
    const auto use = [&ran](int) { ran = true; };
    CHECK_EQ(provisioning_error(sub.run(use, local(one))).cause.message, "the parent locator is closed");
    const std::string subject = key_of<Subcontext<int>>(name).to_string() + ": ";
    CHECK_EQ(failure_text(sub.run(use)), subject + "the local dependency fixtures::Arg is not given");
    bool undeclared = false;
    CHECK_EQ(failure_text(sub.run(use, local(one), local(undeclared))),
             subject + "bool is not declared as a local dependency");
    CHECK_EQ(journal.text(), "");
    CHECK(!ran);
}

// The counterpart of TestSubcontextRunsOwnTheirComponents for classes that release in their
// destructors and can be neither copied nor moved, and of the part of TestSubcontextRunFailures
// about a constructor that fails, for one that throws.
TEST(the_components_of_a_run_are_destroyed_in_reverse_order) {
    Journal journal;
    const Module requests = module(make<Session>(), make<Handler>(), make<Faulty>());
    const Module app = module(make<Journal>().from_reference(journal),
                              make<Connection>(),
                              make_subcontext<Handler>(requests).local<RequestId>(),
                              make_subcontext<Faulty>(requests).local<RequestId>());
    {
        const Locator context = must_produce(app, Activation(), roots<Subcontext<Handler>, Subcontext<Faulty>>());
        CHECK_EQ(journal.text(), "+connection");
        const Subcontext<Handler>& handlers = context.get<Subcontext<Handler>>();
        // every run constructs anew; what falls back to the enclosing module is the one object of
        // the enclosing locator
        constexpr int runs = 2;
        for (int id = 1; id <= runs; ++id) {
            journal.reset();
            RequestId request_id{id};
            const auto shared = handlers.run(
                [&](const Handler& handler) {
                    journal.add("use");
                    return handler.session->connection;
                },
                local(request_id));
            CHECK(value_of(shared) == &context.get<Connection>());
            const std::string n = std::to_string(id);
            CHECK_EQ(journal.text(), "+session#" + n + ",+handler#" + n + ",use,-handler#" + n + ",-session#" + n);
        }

        // the function throws: the components of the run are gone when the exception arrives
        journal.reset();
        RequestId throwing{3};
        bool passed_through = false;
        try {
            static_cast<void>(
                handlers.run([](const Handler&) { throw std::runtime_error("stop"); }, local(throwing)));
        } catch (const std::runtime_error& stop) {
            passed_through = std::string_view(stop.what()) == "stop";
            CHECK_EQ(journal.text(), "+session#3,+handler#3,-handler#3,-session#3");
        }
        CHECK(passed_through);

        // a constructor of the run throws: what the run made is destroyed, the function does not run
        journal.reset();
        RequestId faulty{4};
        bool ran = false;
        const auto failed =
            context.get<Subcontext<Faulty>>().run([&ran](const Faulty&) { ran = true; }, local(faulty));
        const ProvisioningError error = provisioning_error(failed);
        CHECK_EQ(error.key.to_string(), key_of<Faulty>().to_string());
        CHECK_EQ(error.cause.message, "boom");
        CHECK(error.cause.exception != nullptr);
        CHECK(error.binding.has_value() && *error.binding == requests.bindings()[2]);
        CHECK(error.cleanup.empty());
        CHECK(!ran);
        CHECK_EQ(journal.text(), "+session#4,-session#4");

        // the enclosing locator is untouched: it has its components and serves further runs
        CHECK(!context.closed());
        CHECK(context.find<Connection>() != nullptr);
        journal.reset();
        RequestId next{5};
        CHECK(handlers.run([](Handler* handler) { return handler != nullptr; }, local(next)).value_or(false));
        CHECK_EQ(journal.text(), "+session#5,+handler#5,-handler#5,-session#5");
        journal.reset();
    }
    CHECK_EQ(journal.text(), "-connection");
}

// TestSubcontextRunFailures. The zero Subcontext cannot be written; the function that is nil is the
// case marked OPEN below.
TEST(a_run_fails_without_leaving_anything_behind) {
    Journal journal;
    constexpr int factor = 2;
    const auto scaled = functoid([](int n, bool flag) -> std::expected<int, std::string> {
                            if (flag) {
                                return std::unexpected("boom");
                            }
                            return n * factor;
                        })
                            .annotate_arg(0, "n")
                            .add_dependency<std::string>("a");
    const Module app = module(
        make_subcontext<int>(module(res(journal, "a"), make<int>().from(scaled)))
            .local<int>("n")
            .local<bool>()
            .local<double>(),
        make_subcontext<std::string>(module(res(journal, "b")))
            .extract_with(functoid([](const std::string&) -> std::expected<std::string, std::string> {
                              return std::unexpected("boom");
                          }).annotate_arg(0, "b")));
    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>, Subcontext<std::string>>());
    const Subcontext<int>& sub = context.get<Subcontext<int>>();
    int n = 21;
    bool flag = false;
    CHECK_EQ(run_sub<int>(sub, local("n", n), local(flag)), factor * n);

    bool ran = false;
    const auto use = [&ran](int) { ran = true; };
    const std::string subject = key_of<Subcontext<int>>().to_string() + ": ";
    journal.reset();
    CHECK_EQ(failure_text(sub.run(use, local("n", n))), subject + "the local dependency bool is not given");
    CHECK_EQ(failure_text(sub.run(use, local(flag))), subject + "the local dependency int@n is not given");
    std::string undeclared_text = "x";
    CHECK_EQ(failure_text(sub.run(use, local("n", n), local(flag), local(undeclared_text))),
             subject + key_of<std::string>().to_string() + " is not declared as a local dependency");
    int undeclared_number = 1;
    CHECK_EQ(failure_text(sub.run(use, local("n", n), local(flag), local(undeclared_number))),
             subject + "int is not declared as a local dependency");
    bool again = true;
    CHECK_EQ(failure_text(sub.run(use, local("n", n), local(flag), local(again))),
             subject + "the local dependency bool is given twice");
    // Gore has words of its own for the zero LocalValue; here it is a key that is not declared
    CHECK(failure_text(sub.run(use, local("n", n), local(flag), LocalValue{}))
              .ends_with("is not declared as a local dependency"));
    CHECK_EQ(failure_text(sub.run(use)), subject + "the local dependency int@n is not given");
    // the function of a run takes what the run makes
    CHECK_EQ(failure_text(sub.run([](const std::string&) {}, local("n", n), local(flag))),
             subject + "the function of a run takes the int that the run makes, and nothing else");
    CHECK_EQ(failure_text(sub.run([](int, bool) {}, local("n", n), local(flag))),
             subject + "the function of a run takes the int that the run makes, and nothing else");
    // nothing was constructed for a run that was refused
    CHECK_EQ(journal.text(), "");
    CHECK(!ran);

    // a declared local dependency that nothing needs may be given or not
    double spare = 1.5;
    CHECK_EQ(run_sub<int>(sub, local("n", n), local(flag), local(spare)), factor * n);

    // a constructor of the run fails: what the run acquired is released
    journal.reset();
    bool raised = true;
    const ProvisioningError failed = provisioning_error(sub.run(use, local("n", n), local(raised)));
    CHECK_EQ(failed.key.to_string(), "int");
    CHECK_EQ(failed.cause.message, "boom");
    const std::string* boom = std::any_cast<std::string>(&failed.cause.error);
    CHECK(boom != nullptr && *boom == "boom");
    CHECK(failed.cleanup.empty());
    CHECK_EQ(journal.text(), "open a,close a");
    CHECK(!ran);

    // so it is when the extractor fails
    journal.reset();
    bool extracted = false;
    const ProvisioningError unextracted = provisioning_error(
        context.get<Subcontext<std::string>>().run([&extracted](const std::string&) { extracted = true; }));
    CHECK_EQ(unextracted.key.to_string(), key_of<std::string>().to_string());
    CHECK_EQ(unextracted.cause.message, "boom");
    CHECK(unextracted.cleanup.empty());
    CHECK_EQ(journal.text(), "open b,close b");
    CHECK(!extracted);

    // the enclosing locator is untouched
    CHECK(!context.closed());
    CHECK_EQ(run_sub<int>(sub, local("n", n), local(flag)), factor * n);
}

// TestSubcontextRunsOwnTheirComponents says that a failing release comes back and that the others
// still run, and asserts neither.
TEST(a_failing_release_of_a_run_comes_back) {
    Journal journal;
    const auto leaky = make<std::string>()
                           .named("leaky")
                           .from_resource(
                               [&journal] {
                                   journal.add("open leaky");
                                   return std::string("leaky");
                               },
                               [&journal](std::string&) {
                                   journal.add("close leaky");
                                   throw std::runtime_error("leak");
                               })
                           .add_dependency<std::string>("first");
    const Module app = module(make_subcontext<std::string>(
        module(res(journal, "first"), leaky, res(journal, "last").add_dependency<std::string>("leaky"),
               make<std::string>().from([](const std::string& last) { return last; }).annotate_arg(0, "last"))));
    const Locator context = must_produce(app, Activation(), roots<Subcontext<std::string>>());
    const auto ran = context.get<Subcontext<std::string>>().run([&journal](const std::string& made) {
        journal.add("use " + made);
        return made;
    });
    REQUIRE(!ran.has_value());
    const std::vector<ReleaseError>* errors = std::get_if<std::vector<ReleaseError>>(&ran.error().cause);
    REQUIRE(errors != nullptr);
    REQUIRE_EQ(errors->size(), 1U);
    CHECK_EQ((*errors)[0].to_string(), "release of " + key_of<std::string>("leaky").to_string() + ": leak");
    CHECK((*errors)[0].exception != nullptr);
    CHECK_EQ(journal.text(), "open first,open leaky,open last,use last,close last,close leaky,close first");
}

// As in Gore, the error of the function comes back together with the errors of the release.
TEST(a_failing_release_of_a_run_comes_back_with_the_error_of_the_function) {
    const auto leaky = make<std::string>().from_resource([] { return std::string("leaky"); },
                                                         [](std::string&) { throw std::runtime_error("leak"); });
    const Module app = module(make_subcontext<std::string>(module(leaky)));
    const Locator context = must_produce(app, Activation(), roots<Subcontext<std::string>>());
    const auto ran = context.get<Subcontext<std::string>>().run(
        [](const std::string&) -> std::expected<void, std::string> { return std::unexpected("boom"); });
    REQUIRE(!ran.has_value());
    CHECK(ran.error().to_string().contains("boom"));
    CHECK(ran.error().to_string().contains("release of " + key_of<std::string>().to_string() + ": leak"));
    // the cause is the failure of the function; what the release threw is beside it
    CHECK(std::holds_alternative<Failure>(ran.error().cause));
    REQUIRE_EQ(ran.error().cleanup.size(), 1U);
    CHECK(ran.error().cleanup[0].exception != nullptr);
}

// TestSubcontextRunFailures: a function that is nil is refused.
TEST(a_null_function_is_refused) {
    const Module app = module(make_subcontext<int>(module(make<int>().from_value(1))));
    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>>());
    void (*const no_function)(int) = nullptr;
    CHECK(failure_text(context.get<Subcontext<int>>().run(no_function)).contains("the function is null"));
}

// TestSubcontextsNest.
TEST(subcontexts_nest) {
    // request > transaction; the inner run sees the components and the local dependencies of the
    // outer run
    const auto inner = make_subcontext<Tx>(module(make<Tx>()));
    const auto outer =
        make_subcontext<Lines>(
            module(inner,
                   make<std::string>()
                       .named("user")
                       .from([](const std::string& request) { return "user-of-" + request; })
                       .annotate_arg(0, "request"),
                   make<Lines>().from([](const Subcontext<Tx>& transactions) -> std::expected<Lines, std::string> {
                       constexpr int transactions_per_request = 2;
                       Lines out;
                       for (int i = 0; i < transactions_per_request; ++i) {
                           const auto ran = transactions.run(
                               [&out](const Tx& tx) { out.push_back(tx.request + "/" + tx.user + "/" + tx.db); });
                           if (!ran.has_value()) {
                               return std::unexpected(ran.error().to_string());
                           }
                       }
                       return out;
                   })))
            .local<std::string>("request");
    const Module app = module(outer, make<std::string>().named("db").from_value("db"));

    const Locator context = must_produce(app, Activation(), roots<Subcontext<Lines>>());
    std::string request_name = "r1";
    const Lines got = run_sub<Lines>(context.get<Subcontext<Lines>>(), local("request", request_name));
    CHECK(got == Lines({"r1/user-of-r1/db", "r1/user-of-r1/db"}));
    // the outer locator made what both levels share, and only that
    const Key db = key_of<std::string>("db");
    const Key of_requests = key_of<Subcontext<Lines>>();
    CHECK_EQ(keys_text(context.keys(), " "), keys_text({db, of_requests}, " "));
    check_passes(verify(app, Verification().roots<Subcontext<Lines>>()));

    // the plan of a run of the outer subcontext has the plan of a run of the inner one; each level
    // imports what it takes from the level around it
    const Key request_key = key_of<std::string>("request");
    const Key user = key_of<std::string>("user");
    const Key of_transactions = key_of<Subcontext<Tx>>();
    const Step* outer_step = context.plan().step(of_requests);
    REQUIRE(outer_step != nullptr && outer_step->subplan.has_value());
    CHECK_EQ(keys_text(outer_step->dependencies, " "), keys_text({db}, " "));
    const Plan& per_request = *outer_step->subplan;
    CHECK_EQ(steps_text(per_request), "local " + request_key.to_string() + "|import " + db.to_string() + "|make " +
                                          user.to_string() + "|make " + of_transactions.to_string() + "|make " +
                                          key_of<Lines>().to_string());
    const Step* inner_step = per_request.step(of_transactions);
    REQUIRE(inner_step != nullptr && inner_step->subplan.has_value());
    CHECK_EQ(keys_text(inner_step->dependencies, " "), keys_text({request_key, user, db}, " "));
    CHECK_EQ(steps_text(*inner_step->subplan), "import " + request_key.to_string() + "|import " + user.to_string() +
                                                   "|import " + db.to_string() + "|make fixtures::Tx");
}

// TestSubcontextConcurrentRuns, and runs that are in progress at the same time.
TEST(runs_from_several_threads_have_components_of_their_own) {
    constexpr int threads = 16;
    constexpr int runs_per_thread = 100;
    std::atomic<int> globals_made = 0;
    std::atomic<int> services_made = 0;
    const Module per_run = module(make<LocalService>().from([&services_made](const GlobalService& main, Arg value) {
        ++services_made;
        return LocalServiceGood(main, value);
    }));
    const Module app = module(make<GlobalServiceDependency>(),
                              make<GlobalService>().from([&globals_made](const GlobalServiceDependency& dependency) {
                                  ++globals_made;
                                  return GlobalService(dependency);
                              }),
                              make_subcontext<int>(per_run).extract_with(&local_sum).local<Arg>(),
                              make_subcontext<LocalService>(per_run).local<Arg>());
    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>, Subcontext<LocalService>>());

    // every thread runs many times and tells what went wrong first
    const Subcontext<int>& sums = context.get<Subcontext<int>>();
    std::vector<std::string> failures(threads);
    {
        std::vector<std::jthread> pool;
        for (int t = 0; t < threads; ++t) {
            pool.emplace_back([&sums, &failure = failures[static_cast<std::size_t>(t)], t] {
                try {
                    for (int i = 0; i < runs_per_thread; ++i) {
                        Arg arg{t * runs_per_thread + i};
                        const auto got = sums.run([](int sum) { return sum; }, local(arg));
                        if (!got.has_value()) {
                            failure = "run " + std::to_string(arg.value) + ": " + got.error().to_string();
                            return;
                        }
                        if (*got != local_sum_of(arg.value)) {
                            failure = "run " + std::to_string(arg.value) + " made " + std::to_string(*got);
                            return;
                        }
                    }
                } catch (const std::exception& thrown) {
                    failure = thrown.what();
                }
            });
        }
    }
    for (const std::string& failure : failures) {
        CHECK_EQ(failure, "");
    }
    CHECK_EQ(services_made.load(), threads * runs_per_thread);

    // one run per thread, and every function waits until all of them are inside a run: the
    // components of all the runs exist at the same time
    struct Seen {
        const LocalService* service = nullptr;
        const GlobalService* main = nullptr;
        int sum = 0;
        bool together = false;
        std::string failure;
    };
    const Subcontext<LocalService>& services = context.get<Subcontext<LocalService>>();
    std::vector<Seen> seen(threads);
    Rendezvous rendezvous(threads);
    {
        std::vector<std::jthread> pool;
        for (int t = 0; t < threads; ++t) {
            pool.emplace_back([&services, &rendezvous, &mine = seen[static_cast<std::size_t>(t)], t] {
                try {
                    Arg arg{t};
                    const auto ran = services.run(
                        [&rendezvous, &mine](const LocalService& service) {
                            const auto* good = dynamic_cast<const LocalServiceGood*>(&service);
                            mine.service = &service;
                            mine.main = good == nullptr ? nullptr : good->main();
                            mine.together = rendezvous.arrive();
                            mine.sum = service.local_sum();
                        },
                        local(arg));
                    if (!ran.has_value()) {
                        mine.failure = ran.error().to_string();
                    }
                } catch (const std::exception& thrown) {
                    mine.failure = thrown.what();
                }
            });
        }
    }
    std::vector<const LocalService*> distinct;
    for (int t = 0; t < threads; ++t) {
        const Seen& one = seen[static_cast<std::size_t>(t)];
        CHECK_EQ(one.failure, "");
        CHECK(one.together);
        CHECK_EQ(one.sum, local_sum_of(t));
        // what falls back to the enclosing module is shared
        CHECK(one.main == &context.get<GlobalService>());
        distinct.push_back(one.service);
    }
    std::ranges::sort(distinct);
    const auto repeated = std::ranges::unique(distinct);
    distinct.erase(repeated.begin(), repeated.end());
    CHECK_EQ(distinct.size(), static_cast<std::size_t>(threads));
    CHECK_EQ(services_made.load(), threads * runs_per_thread + threads);
    CHECK_EQ(globals_made.load(), 1);
}

// ---- planning ----

// TestSubcontextInPlans. A binding does not tell here which local dependencies its subcontext
// declares: the plan of a run and the runs themselves show them.
TEST(a_plan_shows_a_subcontext_and_the_plan_of_its_runs) {
    const Module app = module(
        globals(),
        // shadowed inside the subcontext by a local dependency
        make<Arg>().from_value(Arg{1}),
        make_subcontext<int>(module(make<LocalService>().from<LocalServiceGood>()))
            .extract_with(&local_sum)
            .local<Arg>()
            .local<bool>(),
        make<std::string>().from([](const Subcontext<int>&) { return std::string(); }));
    const Plan planned = must_plan(app, Activation(), roots<std::string>());
    // what the runs take from the module is made before the subcontext; the Arg of the module is
    // not needed
    CHECK_EQ(steps_text(planned), "make fixtures::GlobalServiceDependency|make fixtures::GlobalService|"
                                  "make dicxx::Subcontext<int>|make std::string");
    const Step* step = planned.step(key_of<Subcontext<int>>());
    REQUIRE(step != nullptr);
    CHECK_EQ(keys_text(step->dependencies, " "), "fixtures::GlobalService");
    REQUIRE(step->subplan.has_value());
    // an ordinary step has no plan of a run
    CHECK(!planned.steps()[0].subplan.has_value());

    // also when the module defines the subcontext first
    const Module reordered = module(make_subcontext<int>(module(make<LocalService>().from<LocalServiceGood>()))
                                        .extract_with(&local_sum)
                                        .local<Arg>(),
                                    globals());
    CHECK_EQ(steps_text(must_plan(reordered, Activation(), roots<Subcontext<int>>())),
             "make fixtures::GlobalServiceDependency|make fixtures::GlobalService|make dicxx::Subcontext<int>");

    // the plan of a run: what comes from outside, the local dependency that is needed, what is made
    CHECK_EQ(steps_text(*step->subplan),
             "import fixtures::GlobalService|local fixtures::Arg|make fixtures::LocalService");
    CHECK_EQ(keys_text(step->subplan->roots(), " "), "fixtures::LocalService");
    CHECK_EQ(keys_text(step->subplan->imports(), " "), "fixtures::GlobalService");
    // a local dependency that is declared and that no run needs is not part of the plan of a run
    CHECK(step->subplan->step(key_of<bool>()) == nullptr);
    // the runs follow their plan: the argument is the one of the caller, also when the locator has
    // the one of the module
    const Locator context = must_produce(app, Activation(), roots<Subcontext<int>, Arg>());
    CHECK_EQ(keys_text(context.keys(), " "),
             "fixtures::GlobalServiceDependency fixtures::GlobalService fixtures::Arg dicxx::Subcontext<int>");
    Arg given{5};
    CHECK_EQ(run_sub<int>(context.get<Subcontext<int>>(), local(given)), local_sum_of(given.value));
    CHECK_EQ(failure_text(context.get<Subcontext<int>>().run([](int) {})),
             "dicxx::Subcontext<int>: the local dependency fixtures::Arg is not given");

    const std::string text = planned.to_string();
    for (const std::string_view fragment : {
             "\n  make dicxx::Subcontext<int> := subcontext() -> dicxx::Subcontext<int> (core/subcontext_test.cpp:",
             "\n    each run, for fixtures::LocalService:\n      import fixtures::GlobalService\n"
             "      local fixtures::Arg\n"
             "      make fixtures::LocalService := "
             "fixtures::LocalServiceGood(fixtures::GlobalService, fixtures::Arg) -> fixtures::LocalServiceGood "
             "(core/subcontext_test.cpp:",
             "\n  make std::string := ",
         }) {
        if (!text.contains(fragment)) {
            testing::report(std::source_location::current(),
                            "the rendering lacks \"" + std::string(fragment) + "\":\n" + text);
        }
    }
}

// TestSubcontextPlanningFailures.
TEST(planning_and_verification_look_into_a_subcontext) {
    const auto sub =
        make_subcontext<int>(module(make<LocalService>().from<LocalServiceGood>())).extract_with(&local_sum);
    const auto needs = make<LocalService>().from<LocalServiceGood>();
    const Module missing = module(make<GlobalServiceDependency>().from_value(GlobalServiceDependency{}),
                                  make<GlobalService>(),
                                  make_subcontext<int>(module(needs)).extract_with(&local_sum));
    // a key that neither the subcontext nor the module binds is missing when the module is planned
    const std::vector<Issue> unbound = plan_issues(missing, Activation(), roots<Subcontext<int>>());
    REQUIRE_EQ(unbound.size(), 1U);
    CHECK(unbound[0].kind == IssueKind::missing_binding);
    CHECK_EQ(unbound[0].key.to_string(), "fixtures::Arg");
    CHECK_EQ(keys_text(unbound[0].path, " > "), "dicxx::Subcontext<int> > fixtures::LocalService > fixtures::Arg");
    REQUIRE_EQ(unbound[0].bindings.size(), 1U);
    CHECK(unbound[0].bindings[0] == only(needs));
    // the verifier says the same, without an activation
    const Report unverified = verify(missing, Verification().roots<Subcontext<int>>());
    REQUIRE_EQ(unverified.failures.size(), 1U);
    CHECK(unverified.failures[0].issue.kind == IssueKind::missing_binding);
    CHECK_EQ(unverified.failures[0].issue.key.to_string(), "fixtures::Arg");
    CHECK_EQ(keys_text(unverified.failures[0].issue.path, " > "), keys_text(unbound[0].path, " > "));
    CHECK(!unverified.ok());

    // a component of the module that the runs need cannot itself need the subcontext
    const Module cyclic =
        module(sub, make<GlobalService>().from([](const Subcontext<int>&) -> GlobalService* { return nullptr; }),
               make<Arg>().from_value(Arg{0}));
    const std::vector<Issue> circular = plan_issues(cyclic, Activation(), roots<Subcontext<int>>());
    REQUIRE_EQ(circular.size(), 1U);
    CHECK(circular[0].kind == IssueKind::dependency_cycle);
    CHECK_EQ(keys_text(circular[0].cycle, " > "),
             "dicxx::Subcontext<int> > fixtures::LocalService > fixtures::GlobalService");

    // an unused binding inside a subcontext; a module shared by two subcontexts
    const Module shared = module(make<std::string>().tagged(Repo::prod).from_value("p"),
                                 make<std::string>().tagged(Repo::dummy).from_value("d"),
                                 make<std::string>().from_value("default"));
    const Module two = module(make_subcontext<std::string>(shared).named("a").tagged(World::real),
                              make_subcontext<std::string>(shared).named("a").tagged(World::mock));
    const Verification of_a = Verification().root(key_of<Subcontext<std::string>>("a"));
    const Report overridden = verify(two, of_a);
    CHECK(!overridden.ok());
    CHECK(overridden.failures.empty());
    REQUIRE_EQ(overridden.unused.size(), 1U);
    CHECK(overridden.unused[0] == shared.bindings()[2]);

    // One module serves two subcontexts. Its default is selected in the first, under dummy, and
    // never in the second, which exists under prod only: selected somewhere is not unused.
    const Module fork =
        module(make<std::string>().tagged(Repo::prod).from_value("p"), make<std::string>().from_value("default"));
    const Module uneven = module(make_subcontext<std::string>(fork).named("a").tagged(World::real),
                                 make_subcontext<std::string>(fork).named("a").tagged(World::mock, Repo::prod));
    check_passes(verify(uneven, of_a.exclude(World::mock, Repo::dummy)));
    // without the first subcontext nothing selects the default
    const Report narrowed = verify(uneven, of_a.exclude(World::mock, Repo::dummy).exclude(World::real));
    CHECK(!narrowed.ok());
    REQUIRE_EQ(narrowed.unused.size(), 1U);
    CHECK(narrowed.unused[0] == fork.bindings()[1]);
}

// The static assertions at the top of this file, seen at run time.
TEST(a_subcontext_is_verified_during_constant_evaluation) {
#if DICXX_DEFINE_STATIC
    CHECK(served_wiring.ok);
    CHECK(std::string_view(served_wiring.message).starts_with("verification passed"));
    const std::string message(unserved_wiring.message);
#else
    const std::string message = verify(unserved(), Verification().roots<Subcontext<int>>()).to_string();
#endif
    CHECK(message.starts_with("verification failed: 1 failure, 0 unused bindings"));
    CHECK(message.contains("missing binding: fixtures::Arg\n"
                           "    path: dicxx::Subcontext<int> -> fixtures::LocalService -> fixtures::Arg\n"
                           "    needed by:\n"
                           "        make fixtures::LocalService := fixtures::LocalServiceGood(fixtures::GlobalService, "
                           "fixtures::Arg) -> fixtures::LocalServiceGood (core/subcontext_test.cpp:"));
    // the same answer at run time
    CHECK_EQ(verify(unserved(), Verification().roots<Subcontext<int>>()).to_string(), message);
    check_passes(verify(served(), Verification().roots<Subcontext<int>>()));
}

// ---- definitions ----

// TestSubcontextDefinitions. A binding does not tell which local dependencies its subcontext
// declares, so runs show them: a declared one is accepted, any other is refused. The mistakes that
// do not compile are in fail/subcontext_misuse.cpp; a local dependency without a type, a context as
// a local dependency and the zero SubcontextDsl cannot be written.
TEST(the_definition_of_a_subcontext_is_a_value) {
    constexpr int made = 1;
    const Module inner = module(make<int>().from_value(made));
    const std::uint_least32_t at = std::source_location::current().line() + 1;
    const auto base = make_subcontext<int>(inner);
    const Binding binding = only(base);
    CHECK_EQ(binding.key().to_string(), "dicxx::Subcontext<int>");
    CHECK(binding.kind() == BindingKind::make);
    CHECK(binding.defects().empty());
    CHECK_EQ(binding.origin().line(), at);

    // every step is a definition of its own and leaves the one it started from as it was
    const auto named = base.named("n").tagged(Repo::prod).local<std::string>();
    const auto more = named.local<bool>();
    const auto other = named.local<double>();
    const Binding named_binding = only(named);
    CHECK_EQ(named_binding.key().to_string(), "dicxx::Subcontext<int>@n");
    REQUIRE_EQ(named_binding.tags().size(), 1U);
    CHECK_EQ(named_binding.tags()[0].to_string(), "repo:prod");
    CHECK_EQ(module(base, named, more, other, base, more).bindings().size(), 4U);
    // a derived definition did not change the one it was derived from
    CHECK(only(base) == binding);
    CHECK(only(base).tags().empty());

    std::string text;
    bool flag = false;
    double number = 0;
    const auto use = [](int) {};
    const std::string undeclared = " is not declared as a local dependency";
    {
        const Locator context = must_produce(module(base), Activation{Repo::prod}, roots<Subcontext<int>>());
        const Subcontext<int>& sub = context.get<Subcontext<int>>();
        CHECK_EQ(run_sub<int>(sub), made);
        CHECK(failure_text(sub.run(use, local(text))).ends_with(undeclared));
    }
    {
        const Locator context = must_produce(module(named), Activation{Repo::prod}, {key_of<Subcontext<int>>("n")});
        const Subcontext<int>& sub = context.get<Subcontext<int>>("n");
        CHECK_EQ(run_sub<int>(sub, local(text)), made);
        CHECK(failure_text(sub.run(use, local(text), local(flag))).ends_with("bool" + undeclared));
        CHECK(failure_text(sub.run(use, local(text), local(number))).ends_with("double" + undeclared));
    }
    {
        const Locator context = must_produce(module(more), Activation{Repo::prod}, {key_of<Subcontext<int>>("n")});
        const Subcontext<int>& sub = context.get<Subcontext<int>>("n");
        CHECK_EQ(run_sub<int>(sub, local(text), local(flag)), made);
        CHECK(failure_text(sub.run(use, local(text), local(flag), local(number))).ends_with("double" + undeclared));
    }
    {
        const Locator context = must_produce(module(other), Activation{Repo::prod}, {key_of<Subcontext<int>>("n")});
        const Subcontext<int>& sub = context.get<Subcontext<int>>("n");
        CHECK_EQ(run_sub<int>(sub, local(text), local(number)), made);
        CHECK(failure_text(sub.run(use, local(text), local(number), local(flag))).ends_with("bool" + undeclared));
    }

    // grown one key at a time, then two siblings: what is derived from the first later must not
    // see what the second was given
    const auto grown = base.local<std::string>("a").local<std::string>("b").local<std::string>("c");
    const auto first = grown.local<std::string>("first");
    const auto second = grown.local<std::string>("second");
    const auto later = first.named("later");
    {
        const Locator context = must_produce(module(later, second), Activation(),
                                             {key_of<Subcontext<int>>("later"), key_of<Subcontext<int>>()});
        const Subcontext<int>& of_first = context.get<Subcontext<int>>("later");
        const Subcontext<int>& of_second = context.get<Subcontext<int>>();
        const LocalValue a = local("a", text);
        const LocalValue b = local("b", text);
        const LocalValue c = local("c", text);
        CHECK_EQ(run_sub<int>(of_first, a, b, c, local("first", text)), made);
        CHECK(failure_text(of_first.run(use, a, b, c, local("second", text))).ends_with("@second" + undeclared));
        CHECK_EQ(run_sub<int>(of_second, a, b, c, local("second", text)), made);
        CHECK(failure_text(of_second.run(use, a, b, c, local("first", text))).ends_with("@first" + undeclared));
    }
}

// TestSubcontextDefinitions, the definition errors: those that are still found when a module is
// validated.
TEST(the_definition_errors_of_a_subcontext_are_reported) {
    const Module inner = module(make<int>().from_value(1));
    CHECK_EQ(definition_errors_text(make_subcontext<int>(inner)), "");

    // a value that is not an enumerator, and two choices of one axis
    constexpr int no_enumerator = 7;
    const auto bad_tag = make_subcontext<int>(inner).tagged(static_cast<Repo>(no_enumerator));
    CHECK(definition_errors_text(bad_tag).contains("binding of dicxx::Subcontext<int>: a value that is not an "
                                                   "enumerator was given as a choice of the axis \"repo\""));
    const auto contradiction = make_subcontext<int>(inner).tagged(Repo::prod, Repo::dummy);
    CHECK(definition_errors_text(contradiction).contains("two choices of the axis \"repo\": \"prod\" and \"dummy\""));

    // a faulty extractor, and a later extract_with that replaces it
    const auto identity_of_int = [](int i) { return i; };
    constexpr std::size_t no_parameter = 1;
    const auto faulty =
        make_subcontext<int>(inner).extract_with(functoid(identity_of_int).annotate_arg(no_parameter, "x"));
    CHECK(definition_errors_text(faulty).contains("binding of dicxx::Subcontext<int>: extract_with: "));
    CHECK(definition_errors_text(faulty).contains("has no parameter 1 (it has 1)"));
    CHECK_EQ(definition_errors_text(faulty.extract_with(identity_of_int)), "");

    // a mistake in the module of a subcontext, also of a subcontext inside a subcontext
    const std::uint_least32_t at = std::source_location::current().line() + 1;
    const auto mistaken = make<int>().from(identity_of_int).annotate_arg(no_parameter, "x");
    const auto around = make_subcontext<int>(module(mistaken));
    const std::vector<DefinitionError> errors = module(around).validate();
    REQUIRE_EQ(errors.size(), 1U);
    CHECK_EQ(errors[0].key.to_string(), "int");
    CHECK_EQ(errors[0].origin.line(), at);
    CHECK(errors[0].message.contains("has no parameter 1 (it has 1)"));
    const Module nested = module(make_subcontext<std::string>(module(around, make<std::string>().from_value("s"))));
    REQUIRE_EQ(nested.validate().size(), 1U);
    CHECK_EQ(nested.validate()[0].to_string(), errors[0].to_string());
    // planning and verification refuse the module for it
    const auto planned = plan(nested, Activation(), roots<Subcontext<std::string>>());
    REQUIRE(!planned.has_value());
    REQUIRE_EQ(planned.error().definition_errors.size(), 1U);
    CHECK_EQ(planned.error().definition_errors[0].to_string(), errors[0].to_string());
    CHECK(planned.error().issues.empty());
    const Report report = verify(nested, Verification().roots<Subcontext<std::string>>());
    CHECK(!report.ok());
    CHECK(!report.ran());
    REQUIRE_EQ(report.invalid_definitions.size(), 1U);
    CHECK_EQ(report.invalid_definitions[0].to_string(), errors[0].to_string());

    // an axis that only the module of a subcontext uses is an axis of the whole
    const Module two_axes = module(make<int>().tagged(Repo::prod).from_value(1),
                                   make_subcontext<int>(module(make<int>().tagged(World::mock).from_value(2))));
    REQUIRE_EQ(two_axes.axes().size(), 2U);
    CHECK_EQ(two_axes.axes()[0].axis_name(), "repo");
    CHECK_EQ(two_axes.axes()[1].axis_name(), "world");
    CHECK(two_axes.validate().empty());
    const Module clash = module(make<int>().tagged(Repo::prod).from_value(1),
                                make_subcontext<int>(module(make<int>().tagged(OtherRepo::other).from_value(2))));
    const std::vector<DefinitionError> clashes = clash.validate();
    REQUIRE_EQ(clashes.size(), 1U);
    CHECK(clashes[0].message.starts_with("the axis name \"repo\" is used by two enumerations: "));
}
