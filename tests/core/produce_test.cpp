// Provisioning: a plan is executed into a locator, the locator ends the lives of its components in
// the reverse order of their construction, and a failure on the way leaves nothing behind.
//
// The tests are those of produce_test.go of Gore (github.com/7mind/gore, MIT licence) at revision
// 742f5dd; each names the Go test it comes from. What has no counterpart here is not ported:
// TestNilComponents (a null result is a failure, see ownership_test.cpp),
// TestAConstructorThatEndsTheGoroutineLeaksNothing and TestContextOfProvisioning.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <algorithm>
#include <any>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <expected>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <source_location>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/produce_fixtures.hpp"
#include "core/produce_rig.hpp"
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using provisioning::Dsn;
using provisioning::Grudge;
using provisioning::Journal;
using provisioning::Logger;
using provisioning::PgRepo;
using provisioning::Repository;
using provisioning::Service;

enum class Repo { prod, dummy };

using Keys = std::vector<Key>;
using Names = std::initializer_list<std::string_view>;

Key str(std::string_view name) { return key_of<std::string>(name); }

Keys strs(Names names) {
    Keys out;
    for (std::string_view name : names) {
        out.push_back(str(name));
    }
    return out;
}

// res binds the named string key to a resource that records its acquisition and its release and
// depends on the given named string keys.
BoundDsl<std::string> res(Journal& journal, const std::string& name, Names deps) {
    const auto acquire = functoid([&journal, name] {
                             journal.add("open " + name);
                             return name;
                         }).add_dependencies(strs(deps));
    const auto release = [&journal, name](std::string&) { journal.add("close " + name); };
    return make<std::string>().named(name).from_resource(acquire, release);
}

// res_by_result is res with a function that returns the value together with its release function.
BoundDsl<std::string> res_by_result(Journal& journal, const std::string& name, Names deps) {
    const auto acquire = functoid([&journal, name]() -> Resource<std::string> {
                             journal.add("open " + name);
                             return {name, [&journal, name](std::string&) { journal.add("close " + name); }};
                         }).add_dependencies(strs(deps));
    return make<std::string>().named(name).from(acquire);
}

// nothing is the constructor of a component that exists only for its dependencies.
int nothing() { return 0; }

// unreachable fails the test at a place that must not be reached.
void unreachable(std::string_view what) { ::testing::check(false, what); }

Plan must_plan(const Injector& injector, const Module& m, const Activation& activation, const Keys& wanted) {
    auto plan = injector.plan(m, activation, wanted);
    if (!plan.has_value()) {
        ::testing::check(false, "planning failed: " + plan.error().to_string());
        throw ::testing::Abort{};
    }
    return *plan;
}

Locator must_produce(const Injector& injector, const Module& m, const Activation& activation, const Keys& wanted) {
    auto produced = injector.produce(must_plan(injector, m, activation, wanted));
    if (!produced.has_value()) {
        ::testing::check(false, "provisioning failed: " + produced.error().to_string());
        throw ::testing::Abort{};
    }
    return std::move(*produced);
}

// thrown_message returns what() of the std::exception that an exception pointer holds.
std::string thrown_message(const std::exception_ptr& exception) {
    try {
        std::rethrow_exception(exception);
    } catch (const std::exception& e) {
        return e.what();
    } catch (...) {
        return "(not a std::exception)";
    }
}

}  // namespace

// ---- producing and reading ----

// TestProduce
TEST(a_plan_is_produced_into_a_locator) {
    int made = 0;
    const Module m = module(
        make<Repository>().tagged(Repo::prod).from([&made](const Dsn& dsn) {
            ++made;
            return provisioning::new_pg_repo(dsn);
        }),
        make<Dsn>().from_value(Dsn{"pg"}),
        make<Logger>().named("root").from_value(Logger{"log"}),
        make<Service>().from(functoid<&provisioning::new_service>().annotate_arg(1, "root")),
        make<int>().from([] {
            unreachable("a component that no root needs was made");
            return 0;
        }));
    const Injector injector;
    Locator locator = must_produce(injector, m, Activation{Repo::prod}, roots<Service>());
    Service& service = locator.get<Service>();
    Repository& repository = locator.get<Repository>();
    CHECK(service.repo == &repository);
    CHECK_EQ(service.repo->get(7), "pg/7");
    CHECK_EQ(service.log->prefix, "log");
    CHECK_EQ(made, 1);
    CHECK(&locator.get<Logger>("root") == service.log);
    REQUIRE(locator.find<Dsn>() != nullptr);
    CHECK_EQ(locator.find<Dsn>()->value, "pg");
    CHECK(locator.has(key_of<Dsn>()));
    const Keys in_order{key_of<Dsn>(), key_of<Repository>(), key_of<Logger>("root"), key_of<Service>()};
    CHECK(locator.keys() == in_order);
    CHECK_EQ(locator.plan().steps().size(), in_order.size());

    // what no root needed does not exist
    CHECK(locator.find<int>() == nullptr);
    CHECK(!locator.has(key_of<int>()));
    try {
        locator.get<int>();
        unreachable("get returned for a key that the plan did not make");
    } catch (const LookupError& e) {
        CHECK(std::string_view(e.what()).find("no component for the key int") != std::string_view::npos);
    }
    // the unnamed key is another key
    CHECK(locator.find<Logger>() == nullptr);

    // every execution of a plan makes its own components
    auto again = injector.produce(locator.plan());
    REQUIRE(again.has_value());
    CHECK(&again->get<Service>() != &service);
    CHECK(again->get<Service>().repo != &repository);
    CHECK(again->get<Service>().log != service.log);
    CHECK_EQ(made, 2);

    CHECK(!locator.closed());
    CHECK(locator.close().empty());
    CHECK(locator.closed());
    try {
        locator.get<Service>();
        unreachable("get returned after close");
    } catch (const LookupError& e) {
        CHECK(std::string_view(e.what()).find("the locator is closed") != std::string_view::npos);
    }
    CHECK(locator.find<Dsn>() == nullptr);
    CHECK(!locator.has(key_of<Dsn>()));
    // closing one locator does not affect another
    CHECK_EQ(again->get<Service>().repo->get(1), "pg/1");
}

// TestProduce, its end: Go's nil locator and nil plan are, here, a locator that was moved from and
// the default plan.
TEST(a_locator_that_was_moved_from_and_the_default_plan_are_harmless) {
    Locator locator = must_produce(Injector(), module(make<Dsn>().from_value(Dsn{"pg"})), Activation{}, roots<Dsn>());
    Locator taken = std::move(locator);
    CHECK_EQ(taken.get<Dsn>().value, "pg");
    CHECK(locator.closed());
    CHECK(locator.find<Dsn>() == nullptr);
    CHECK(!locator.has(key_of<Dsn>()));
    try {
        locator.get<Dsn>();
        unreachable("get returned for a locator that was moved from");
    } catch (const LookupError&) {
    }
    CHECK(locator.close().empty());
    CHECK_EQ(taken.get<Dsn>().value, "pg");

    auto empty = Injector().produce(Plan());
    REQUIRE(empty.has_value());
    CHECK(empty->keys().empty());
    CHECK(empty->close().empty());
}

// TestProduce, "a nil locator must be harmless": a locator that was moved from answers every
// question like one that has nothing.
TEST(a_locator_that_was_moved_from_has_no_keys_and_an_empty_plan) {
    Locator locator = must_produce(Injector(), module(make<Dsn>().from_value(Dsn{"pg"})), Activation{}, roots<Dsn>());
    Locator taken = std::move(locator);
    CHECK(locator.keys().empty());
    CHECK(locator.plan().steps().empty());
    CHECK_EQ(taken.keys().size(), std::size_t{1});
}

// TestSetsAndModificationsAreProduced
TEST(sets_and_modifications_are_produced) {
    using Fallible = std::expected<std::string, std::string>;
    const Module m = module(
        many<std::string>()
            .named("set")
            .add_value("a")
            .add_value("b")
            .tagged(Repo::prod)
            .add_value("c")
            .tagged(Repo::dummy)
            .add(functoid([](const std::string& k) { return "<" + k + ">"; }).annotate_arg(0, "k")),
        many<std::string>().named("empty"),
        make<std::string>().named("k").from_value("k"),
        // in place
        modify<std::string>().named("k").by([](std::string& s) { s += "1"; }),
        // replaced, with a further dependency
#if DICXX_REFLECTION
        modify<std::string>().named("k").tagged(Repo::prod).by(
            [](const std::string& s, [[=dicxx::named("extra")]] const std::string& e) { return s + e; }),
#else
        // the parameter of a closure cannot be named where it is declared: annotate_arg names it
        modify<std::string>().named("k").tagged(Repo::prod).by(
            functoid([](const std::string& s, const std::string& e) { return s + e; }).annotate_arg(1, "extra")),
#endif
        modify<std::string>().named("k").tagged(Repo::dummy).by([](const std::string& s) { return s + "X"; }),
        modify<std::string>().named("k").by([](const std::string& s) -> Fallible { return s + "3"; }),
        make<std::string>().named("extra").from_value("2"));
    Locator locator = must_produce(Injector(), m, Activation{Repo::prod},
                                   {key_of<Set<std::string>>("set"), key_of<Set<std::string>>("empty")});
    // the elements in the order of their definition; the element sees the modified component
    const Set<std::string>& set = locator.get<Set<std::string>>("set");
    std::string joined;
    for (const std::string& element : set) {
        joined += element + " ";
    }
    CHECK_EQ(joined, "a b <k123> ");
    CHECK_EQ(set.size(), std::size_t{3});
    CHECK_EQ(set[2], "<k123>");
    CHECK(locator.get<Set<std::string>>("empty").empty());
    CHECK_EQ(locator.get<Set<std::string>>("empty").size(), std::size_t{0});
    CHECK_EQ(locator.get<std::string>("k"), "k123");
}

// No Go test. The component that a modification changes is not a dependency of its step, at
// whichever parameter the function takes it: every parameter that has the key of the component
// receives the component as it is so far, not only the first.
TEST(a_modification_receives_its_component_at_every_parameter_that_names_it) {
    const Module m = module(make<std::string>().from_value("k"),
                            modify<std::string>().by([](std::string& s, const std::string& again) {
                                s += &s == &again ? "+itself" : "+another";
                            }),
                            // the same for a component that the modification replaces
                            modify<std::string>().by([](const std::string& s, const std::string& again) {
                                return s + (&s == &again ? "+itself" : "+another");
                            }));
    Locator locator = must_produce(Injector(), m, Activation{}, roots<std::string>());
    CHECK_EQ(locator.get<std::string>(), "k+itself+itself");
}

// ---- releasing ----

// TestResourcesAreReleasedInReverseOrder, with from_resource and with functions that return a
// Resource.
TEST(resources_are_released_in_reverse_order) {
    using Res = BoundDsl<std::string> (*)(Journal&, const std::string&, Names);
    for (const Res bound : {Res{&res}, Res{&res_by_result}}) {
        Journal journal;
        const Module m = module(
            bound(journal, "a", {}), bound(journal, "b", {"a"}), bound(journal, "c", {}),
            make<std::string>().named("plain").from_value("p"),
            many<std::string>().named("set").add([&journal]() -> Resource<std::string> {
                journal.add("open e");
                return {"e", [&journal](std::string&) { journal.add("close e"); }};
            }),
            make<std::string>().named("root").from(
                functoid([] { return std::string(); })
                    .add_dependencies({str("c"), str("b"), key_of<Set<std::string>>("set"), str("plain")})),
            modify<std::string>().named("b").by([&journal](const std::string& b) -> Resource<std::string> {
                journal.add("wrap b");
                return {b + "'", [&journal](std::string&) { journal.add("unwrap b"); }};
            }),
            bound(journal, "unused", {}));
        Locator locator = must_produce(Injector(), m, Activation{}, {str("root")});
        CHECK_EQ(journal.text(), "open a,open b,wrap b,open c,open e");
        CHECK_EQ(locator.get<std::string>("b"), "b'");
        journal.reset();
        CHECK(locator.close().empty());
        CHECK_EQ(journal.text(), "close e,close c,unwrap b,close b,close a");
        // closing again does nothing
        CHECK(locator.close().empty());
        CHECK_EQ(journal.text(), "close e,close c,unwrap b,close b,close a");
    }
}

namespace {

// Named is the key type of the components that release in their destructors.
struct Named {
    explicit Named(std::string text) : name(std::move(text)) {}
    Named(const Named&) = delete;
    Named& operator=(const Named&) = delete;
    virtual ~Named() = default;

    std::string name;
};

// Held records its construction and its destruction as the acquisition and the release of a
// resource.
struct Held : Named {
    Held(Journal& events, const std::string& text) : Named(text), journal(&events) { journal->add("open " + name); }
    ~Held() override { journal->add("close " + name); }

    Journal* journal;
};

// Wrapped replaces a component and refers to it.
struct Wrapped : Named {
    Wrapped(Journal& events, const Named& replaced) : Named(replaced.name + "'"), journal(&events), inner(&replaced) {
        journal->add("wrap " + inner->name);
    }
    // the component that was replaced is still alive
    ~Wrapped() override { journal->add("unwrap " + inner->name); }

    Journal* journal;
    const Named* inner;
};

// held binds the named key to a Held with that name that depends on the given named keys.
BoundDsl<Named> held(Journal& journal, const std::string& name, Names deps) {
    Keys keys;
    for (std::string_view dep : deps) {
        keys.push_back(key_of<Named>(dep));
    }
    const auto construct = functoid([&journal, name] { return Held(journal, name); }).add_dependencies(keys);
    return make<Named>().named(name).from(construct);
}

}  // namespace

// TestResourcesAreReleasedInReverseOrder, with classes that release in their destructors: the form
// that needs nothing from the library.
TEST(destructors_run_in_reverse_order) {
    Journal journal;
    const Module m = module(
        held(journal, "a", {}), held(journal, "b", {"a"}), held(journal, "c", {}),
        make<int>().named("plain").from_value(1),
        many<Named>().named("set").add([&journal] { return Held(journal, "e"); }),
        make<int>().named("root").from(functoid<&nothing>().add_dependencies(
            {key_of<Named>("c"), key_of<Named>("b"), key_of<Set<Named>>("set"), key_of<int>("plain")})),
        modify<Named>().named("b").by([&journal](const Named& b) { return Wrapped(journal, b); }),
        held(journal, "unused", {}));
    {
        Locator locator = must_produce(Injector(), m, Activation{}, {key_of<int>("root")});
        CHECK_EQ(journal.text(), "open a,open b,wrap b,open c,open e");
        CHECK_EQ(locator.get<Named>("b").name, "b'");
        journal.reset();
        // the destructor of the locator closes it
    }
    CHECK_EQ(journal.text(), "close e,close c,unwrap b,close b,close a");
}

// TestEveryReleaseRunsAndFailuresAreReported. A release function fails by throwing: something that
// is a std::exception, or something that is not.
TEST(every_release_runs_and_failures_are_reported) {
    Journal journal;
    const auto failing = [&journal](const std::string& name, void (*how)()) {
        const auto release = [&journal, name, how](std::string&) {
            journal.add("close " + name);
            how();
        };
        return make<std::string>().named(name).from_resource([name] { return name; }, release);
    };
    const Module m = module(
        res(journal, "first", {}),
        failing("fails", [] { throw std::runtime_error("boom"); }),
        failing("panics", [] { throw std::string("bang"); }),
        res(journal, "last", {}),
        make<int>().from(functoid<&nothing>().add_dependencies(strs({"first", "fails", "panics", "last"}))));
    Locator locator = must_produce(Injector(), m, Activation{}, roots<int>());
    journal.reset();
    const std::vector<ReleaseError> errors = locator.close();
    CHECK_EQ(journal.text(), "close last,close panics,close fails,close first");
    REQUIRE_EQ(errors.size(), std::size_t{2});
    CHECK(errors[0].key == str("panics"));
    try {
        std::rethrow_exception(errors[0].exception);
    } catch (const std::string& thrown) {
        CHECK_EQ(thrown, "bang");
    }
    CHECK_EQ(errors[0].to_string(), "release of std::string@panics: an exception that is not a std::exception");
    CHECK(errors[1].key == str("fails"));
    CHECK_EQ(errors[1].message, "boom");
    CHECK_EQ(thrown_message(errors[1].exception), "boom");
    CHECK_EQ(errors[1].to_string(), "release of std::string@fails: boom");
    CHECK(locator.closed());
    CHECK(locator.close().empty());
}

// TestEveryReleaseRunsAndFailuresAreReported, for what Go does not have: a destructor that throws.
TEST(a_destructor_that_throws_is_reported_and_every_other_end_happens) {
    Journal journal;
    const Module m = module(
        res(journal, "first", {}),
        make<Grudge>().from([&journal] { return Grudge(journal, "grudge"); }),
        res(journal, "last", {}),
        make<int>().from(functoid<&nothing>().add_dependencies({str("first"), key_of<Grudge>(), str("last")})));
    const Injector injector;
    {
        Locator locator = must_produce(injector, m, Activation{}, roots<int>());
        journal.reset();
        const std::vector<ReleaseError> errors = locator.close();
        CHECK_EQ(journal.text(), "close last,close grudge,close first");
        REQUIRE_EQ(errors.size(), std::size_t{1});
        CHECK(errors[0].key == key_of<Grudge>());
        CHECK_EQ(errors[0].message, "grudge does not go quietly");
        CHECK_EQ(thrown_message(errors[0].exception), "grudge does not go quietly");
    }
    // the destructor of a locator ends everything too, and drops what is thrown
    journal.reset();
    {
        Locator locator = must_produce(injector, m, Activation{}, roots<int>());
        CHECK(!locator.closed());
    }
    CHECK_EQ(journal.text(), "open first,open last,close last,close grudge,close first");
    // the cleanup after a failed constructor reports it next to the failure
    journal.reset();
    {
        using Fallible = std::expected<double, std::string>;
        const Module failing = module(m, make<double>().from([](int) -> Fallible { return std::unexpected("boom"); }));
        auto produced = injector.produce(must_plan(injector, failing, Activation{}, roots<double>()));
        REQUIRE(!produced.has_value());
        CHECK(produced.error().key == key_of<double>());
        CHECK_EQ(produced.error().cause.message, "boom");
        REQUIRE_EQ(produced.error().cleanup.size(), std::size_t{1});
        CHECK(produced.error().cleanup[0].key == key_of<Grudge>());
        CHECK_EQ(journal.text(), "open first,open last,close last,close grudge,close first");
    }
}

// TestEveryReleaseRunsAndFailuresAreReported, for the value of a Resource: its release function
// runs, then the value is destroyed, and what either of them throws is reported.
TEST(a_resource_whose_value_throws_from_its_destructor_is_reported) {
    Journal journal;
    const Module m = module(
        res(journal, "first", {}),
        make<Grudge>().from([&journal]() -> Resource<Grudge> {
            return {Grudge(journal, "grudge"), [&journal](Grudge& grudge) { journal.add("release " + grudge.name); }};
        }),
        // a release function that throws as well
        make<Grudge>().named("both").from([&journal]() -> Resource<Grudge> {
            const auto release = [&journal](Grudge& grudge) {
                journal.add("release " + grudge.name);
                throw std::runtime_error("the release of both failed");
            };
            return {Grudge(journal, "both"), release};
        }),
        res(journal, "last", {}),
        make<int>().from(functoid<&nothing>().add_dependencies(
            {str("first"), key_of<Grudge>(), key_of<Grudge>("both"), str("last")})));
    Locator locator = must_produce(Injector(), m, Activation{}, roots<int>());
    journal.reset();
    const std::vector<ReleaseError> errors = locator.close();
    CHECK_EQ(journal.text(), "close last,release both,close both,release grudge,close grudge,close first");
    REQUIRE_EQ(errors.size(), std::size_t{3});
    CHECK(errors[0].key == key_of<Grudge>("both"));
    CHECK_EQ(errors[0].message, "the release of both failed");
    CHECK(errors[1].key == key_of<Grudge>("both"));
    CHECK_EQ(errors[1].message, "both does not go quietly");
    CHECK(errors[2].key == key_of<Grudge>());
    CHECK_EQ(errors[2].message, "grudge does not go quietly");
}

// ---- failures ----

// TestAFailedConstructorReleasesWhatWasAcquired. A constructor fails by the error of a
// std::expected, or by throwing.
TEST(a_failed_constructor_releases_what_was_acquired) {
    using Fallible = std::expected<std::string, std::string>;
    Journal journal;
    // fails makes the module with a failing binding and returns the error of producing it
    const auto fails = [&journal](const BoundDsl<std::string>& first, const BoundDsl<std::string>& failing) {
        const Module m = module(first, res(journal, "b", {"a"}), failing, res(journal, "c", {"fail"}),
                                make<int>().from(functoid<&nothing>().add_dependencies(strs({"b", "c"}))));
        const Injector injector;
        auto produced = injector.produce(must_plan(injector, m, Activation{}, roots<int>()));
        REQUIRE(!produced.has_value());
        return std::move(produced.error());
    };

    // an error
    const std::uint_least32_t at = std::source_location::current().line() + 1;
    const auto by_error = make<std::string>().named("fail").from([&journal]() -> Fallible {
        journal.add("try");
        return std::unexpected("boom");
    });
    {
        const ProvisioningError error = fails(res(journal, "a", {}), by_error);
        CHECK(error.key == str("fail"));
        REQUIRE(error.binding.has_value());
        CHECK(*error.binding == by_error.definitions()[0]);
        CHECK_EQ(error.binding->origin().line(), at);
        CHECK_EQ(error.cause.message, "boom");
        const std::string* value = std::any_cast<std::string>(&error.cause.error);
        REQUIRE(value != nullptr);
        CHECK_EQ(*value, "boom");
        CHECK(error.cause.exception == nullptr);
        CHECK(error.cleanup.empty());
        CHECK_EQ(journal.text(), "open a,open b,try,close b,close a");
        // the provider is named as the compiler names the closure: a member of this function for
        // GCC, the place where it stands for Clang
        const std::string message = error.to_string();
#if defined(__clang__)
        CHECK(message.starts_with("cannot make std::string@fail with (lambda at "));
        CHECK(message.contains("core/produce_test.cpp:" + std::to_string(at) + ":"));
#else
        CHECK(message.starts_with("cannot make std::string@fail with a_failed_constructor_releases_what_was_acquired"));
#endif
        CHECK(message.ends_with(" (core/produce_test.cpp:" + std::to_string(at) + "): boom"));
    }

    // an exception becomes an error, after the cleanup
    journal.reset();
    const auto by_exception = make<std::string>().named("fail").from([]() -> std::string {
        throw std::runtime_error("bad " + std::to_string(7));
    });
    {
        const ProvisioningError error = fails(res(journal, "a", {}), by_exception);
        CHECK(error.key == str("fail"));
        REQUIRE(error.binding.has_value());
        CHECK(*error.binding == by_exception.definitions()[0]);
        REQUIRE(error.cause.exception != nullptr);
        try {
            std::rethrow_exception(error.cause.exception);
        } catch (const std::runtime_error& thrown) {
            CHECK_EQ(std::string_view(thrown.what()), "bad 7");
        }
        CHECK_EQ(error.cause.message, "bad 7");
        CHECK(!error.cause.error.has_value());
        CHECK(error.cleanup.empty());
        CHECK_EQ(journal.text(), "open a,open b,close b,close a");
        CHECK(error.to_string().ends_with("): bad 7"));
    }

    // so does an exception that is not a std::exception
    journal.reset();
    {
        const auto by_value = make<std::string>().named("fail").from([]() -> std::string { throw 7; });
        const ProvisioningError error = fails(res(journal, "a", {}), by_value);
        CHECK(error.key == str("fail"));
        try {
            std::rethrow_exception(error.cause.exception);
        } catch (int thrown) {
            CHECK_EQ(thrown, 7);
        }
        CHECK_EQ(error.cause.message, "an exception that is not a std::exception");
        CHECK_EQ(journal.text(), "open a,open b,close b,close a");
    }

    // a failing cleanup is reported next to the failure
    journal.reset();
    {
        const auto release = [&journal](std::string&) {
            journal.add("close a");
            throw std::runtime_error("leak");
        };
        const auto leaky = make<std::string>().named("a").from_resource([] { return std::string("a"); }, release);
        const ProvisioningError error = fails(leaky, by_error);
        CHECK(error.key == str("fail"));
        CHECK_EQ(error.cause.message, "boom");
        REQUIRE_EQ(error.cleanup.size(), std::size_t{1});
        CHECK(error.cleanup[0].key == str("a"));
        CHECK_EQ(thrown_message(error.cleanup[0].exception), "leak");
        CHECK_EQ(journal.text(), "open b,try,close b,close a");
        const std::string_view reported = "): boom; releasing what had been acquired also failed: "
                                          "release of std::string@a: leak";
        CHECK(error.to_string().find(reported) != std::string::npos);
    }
}

// No Go test: an error of Go has a text. Here the description of an error can come out empty, as
// for a std::expected whose error is an empty text. The failure then says that it has no
// description, so that what is printed never ends in nothing.
TEST(a_failure_without_a_description_says_so) {
    using Fallible = std::expected<std::string, std::string>;
    const Module m =
        module(make<std::string>().named("fail").from([]() -> Fallible { return std::unexpected(std::string()); }));
    const Injector injector;
    auto produced = injector.produce(must_plan(injector, m, Activation{}, {str("fail")}));
    REQUIRE(!produced.has_value());
    const ProvisioningError& error = produced.error();
    CHECK(error.key == str("fail"));
    CHECK_EQ(error.cause.message, "the provider reported a failure without a description");
    CHECK(error.to_string().ends_with("): the provider reported a failure without a description"));
    // the error itself is kept as the provider gave it
    const std::string* value = std::any_cast<std::string>(&error.cause.error);
    REQUIRE(value != nullptr);
    CHECK(value->empty());
}

// ---- parent locators ----

// TestInherit
TEST(an_injector_inherits_a_locator) {
    Journal journal;
    const Module base = module(res(journal, "shared", {}), make<Logger>().from_value(Logger{"base"}));
    Locator parent = must_produce(Injector(), base, Activation{}, {str("shared"), key_of<Logger>()});

    const Module app = module(
        res(journal, "own", {"shared"}),
        make<std::string>()
            .named("root")
            .from([](const std::string& own, const Logger& log) { return own + "/" + log.prefix; })
            .annotate_arg(0, "own"));
    // without the parent the key is missing, and that is known at planning
    {
        auto alone = Injector().plan(app, Activation{}, {str("root")});
        REQUIRE(!alone.has_value());
        REQUIRE_EQ(alone.error().issues.size(), std::size_t{2});
        CHECK(alone.error().issues[0].kind == IssueKind::missing_binding);
    }
    const Injector injector(parent);
    const Plan plan = must_plan(injector, app, Activation{}, {str("root")});
    CHECK(plan.imports() == Keys({str("shared"), key_of<Logger>()}));
    auto child = injector.produce(plan);
    REQUIRE(child.has_value());
    CHECK_EQ(child->get<std::string>("root"), "own/base");
    // the child answers for what its parent has, with the component of the parent; it made only
    // its own
    CHECK_EQ(child->get<std::string>("shared"), "shared");
    CHECK(&child->get<std::string>("shared") == &parent.get<std::string>("shared"));
    CHECK(child->has(key_of<Logger>()));
    CHECK(child->keys() == strs({"own", "root"}));
    // a second child of the same parent is independent of the first
    auto sibling = injector.produce(plan);
    REQUIRE(sibling.has_value());
    CHECK(&sibling->get<std::string>("own") != &child->get<std::string>("own"));
    journal.reset();
    CHECK(child->close().empty());
    CHECK_EQ(journal.text(), "close own");
    CHECK_EQ(sibling->get<std::string>("own"), "own");
    CHECK_EQ(parent.get<std::string>("shared"), "shared");
    // a binding of the module shadows the parent
    const Module shadowing = module(app, make<std::string>().named("shared").from_value("local"));
    Locator shadow = must_produce(injector, shadowing, Activation{}, {str("shared")});
    CHECK_EQ(shadow.get<std::string>("shared"), "local");
    CHECK(shadow.plan().imports().empty());
    // a grandchild sees both
#if DICXX_REFLECTION
    const Module below = module(make<int>().from(
        []([[=dicxx::named("own")]] const std::string& a, [[=dicxx::named("shared")]] const std::string& b) {
            return static_cast<int>((a + b).size());
        }));
#else
    const Module below = module(make<int>()
                                    .from([](const std::string& a, const std::string& b) {
                                        return static_cast<int>((a + b).size());
                                    })
                                    .annotate_arg(0, "own")
                                    .annotate_arg(1, "shared"));
#endif
    Locator grand = must_produce(Injector(*sibling), below, Activation{}, roots<int>());
    CHECK_EQ(grand.get<int>(), static_cast<int>(std::string_view("ownshared").size()));
    CHECK(&grand.get<std::string>("shared") == &parent.get<std::string>("shared"));

    // a plan cannot be produced where its imports are not available
    {
        auto orphan = Injector().produce(plan);
        REQUIRE(!orphan.has_value());
        CHECK(orphan.error().key == str("shared"));
        CHECK(!orphan.error().binding.has_value());
        CHECK_EQ(orphan.error().to_string(), "cannot make std::string@shared: the plan imports std::string@shared, "
                                             "which the parent locator does not have");
    }
    // nor under a parent that is closed
    CHECK(grand.close().empty());
    CHECK(shadow.close().empty());
    CHECK(sibling->close().empty());
    CHECK(parent.close().empty());
    journal.reset();
    {
        auto late = injector.produce(plan);
        REQUIRE(!late.has_value());
        CHECK(!late.error().binding.has_value());
        CHECK_EQ(late.error().cause.message, "the parent locator is closed");
        // no component was being made: the error names none
        CHECK_EQ(late.error().to_string(), "the parent locator is closed");
        CHECK_EQ(journal.text(), "");
    }
}

// ---- run ----

// TestRun. A function may return a value here; what Go refuses at run time (a function of the
// wrong shape) does not compile.
TEST(run_makes_the_parameters_of_a_function_and_ends_them) {
    Journal journal;
    const Module m = module(
        res(journal, "a", {}), res(journal, "b", {"a"}),
        make<Logger>().from_value(Logger{"L"}),
        make<std::string>().named("watch").from_resource([] { return std::string("w"); },
                                                         [&journal](std::string&) { journal.add("close watch"); }),
        make<int>().from([] {
            unreachable("a component that is not a root was made");
            return 0;
        }));
    const Injector injector;

    // The parameters are the roots; an error of the function is the error of run. Without static
    // reflection the parameters of a closure have no names where they are declared: the function
    // is given as a functoid, and annotate_arg names them.
    {
#if DICXX_REFLECTION
        auto ran = injector.run(m, Activation{},
                                [&journal]([[=dicxx::named("b")]] const std::string& b,
                                           [[=dicxx::named("watch")]] const std::string& watch,
                                           Logger& log) -> std::expected<void, std::string> {
                                    journal.add("run " + b + " " + watch + " " + log.prefix);
                                    return std::unexpected("boom");
                                });
#else
        auto ran = injector.run(m, Activation{},
                                functoid([&journal](const std::string& b, const std::string& watch,
                                                    Logger& log) -> std::expected<void, std::string> {
                                    journal.add("run " + b + " " + watch + " " + log.prefix);
                                    return std::unexpected("boom");
                                })
                                    .annotate_arg(0, "b")
                                    .annotate_arg(1, "watch"));
#endif
        REQUIRE(!ran.has_value());
        const Failure* failure = std::get_if<Failure>(&ran.error().cause);
        REQUIRE(failure != nullptr);
        CHECK_EQ(failure->message, "boom");
        const std::string* value = std::any_cast<std::string>(&failure->error);
        REQUIRE(value != nullptr);
        CHECK_EQ(*value, "boom");
        CHECK_EQ(ran.error().to_string(), "boom");
        CHECK_EQ(journal.text(), "open a,open b,run b w L,close watch,close b,close a");
    }

    // the value of the function outlives the components
    journal.reset();
    {
#if DICXX_REFLECTION
        auto ran = injector.run(m, Activation{}, [](const Logger& log, [[=dicxx::named("a")]] const std::string& a) {
            return log.prefix + "/" + a;
        });
#else
        auto ran = injector.run(m, Activation{}, functoid([](const Logger& log, const std::string& a) {
                                                     return log.prefix + "/" + a;
                                                 }).annotate_arg(1, "a"));
#endif
        REQUIRE(ran.has_value());
        CHECK_EQ(*ran, "L/a");
        CHECK_EQ(journal.text(), "open a,close a");
    }

    // a function without parameters needs no components; its value may be one that only moves
    journal.reset();
    {
        auto ran = injector.run(m, Activation{}, [] { return std::make_unique<int>(5); });
        REQUIRE(ran.has_value());
        REQUIRE(*ran != nullptr);
        CHECK_EQ(**ran, 5);
        CHECK_EQ(journal.text(), "");
    }

    // a function without a result; a release that fails
    journal.reset();
    {
        const Module leaky = module(make<std::string>().named("x").from_resource(
            [] { return std::string("x"); }, [](std::string&) { throw std::runtime_error("boom"); }));
#if DICXX_REFLECTION
        auto ran = injector.run(leaky, Activation{},
                                [&journal]([[=dicxx::named("x")]] const std::string& x) { journal.add("run " + x); });
#else
        auto ran = injector.run(leaky, Activation{},
                                functoid([&journal](const std::string& x) { journal.add("run " + x); }).annotate_arg(0, "x"));
#endif
        REQUIRE(!ran.has_value());
        const std::vector<ReleaseError>* errors = std::get_if<std::vector<ReleaseError>>(&ran.error().cause);
        REQUIRE(errors != nullptr);
        REQUIRE_EQ(errors->size(), std::size_t{1});
        CHECK((*errors)[0].key == str("x"));
        CHECK_EQ(thrown_message((*errors)[0].exception), "boom");
        CHECK_EQ(journal.text(), "run x");
    }

    // an exception of the function passes through, after the components were released
    journal.reset();
    try {
#if DICXX_REFLECTION
        static_cast<void>(injector.run(m, Activation{}, []([[=dicxx::named("b")]] const std::string&, Logger&) {
            throw std::runtime_error("stop");
        }));
#else
        static_cast<void>(injector.run(m, Activation{}, functoid([](const std::string&, Logger&) {
                                                            throw std::runtime_error("stop");
                                                        }).annotate_arg(0, "b")));
#endif
        unreachable("run returned although its function threw");
    } catch (const std::runtime_error& thrown) {
        CHECK_EQ(std::string_view(thrown.what()), "stop");
    }
    CHECK_EQ(journal.text(), "open a,open b,close b,close a");

    // failures before the function runs
    {
        auto ran = injector.run(m, Activation{}, [](double) { unreachable("the function ran without a plan"); });
        REQUIRE(!ran.has_value());
        const PlanningError* error = std::get_if<PlanningError>(&ran.error().cause);
        REQUIRE(error != nullptr);
        REQUIRE_EQ(error->issues.size(), std::size_t{1});
        CHECK(error->issues[0].kind == IssueKind::missing_binding);
        CHECK(error->issues[0].key == key_of<double>());
    }
    {
        using Fallible = std::expected<int, std::string>;
        const Module failing = module(make<int>().from([]() -> Fallible { return std::unexpected("boom"); }));
        auto ran = injector.run(failing, Activation{}, [](int) { unreachable("the function ran without an int"); });
        REQUIRE(!ran.has_value());
        const ProvisioningError* error = std::get_if<ProvisioningError>(&ran.error().cause);
        REQUIRE(error != nullptr);
        CHECK(error->key == key_of<int>());
        CHECK_EQ(error->cause.message, "boom");
    }
}

// As in Gore, run returns the error of its function together with the errors of releasing the
// components.
TEST(run_reports_a_failed_release_next_to_the_error_of_its_function) {
    const Module leaky = module(make<std::string>().from_resource(
        [] { return std::string("x"); }, [](std::string&) { throw std::runtime_error("the release failed"); }));
    auto ran = Injector().run(leaky, Activation{}, [](const std::string&) -> std::expected<void, std::string> {
        return std::unexpected("the function failed");
    });
    REQUIRE(!ran.has_value());
    const std::string reported = ran.error().to_string();
    CHECK(reported.find("the function failed") != std::string::npos);
    CHECK(reported.find("the release failed") != std::string::npos);
}

// No Go test: the function of Go's Run returns only an error. Here it may return a value, which is
// an object like any other: it is moved to the caller, or it ends with the run when a release
// fails and the run has no value to give. Nothing of it stays behind either way.
TEST(the_value_of_the_function_of_a_run_is_moved_out_and_destroyed) {
    // Receipt counts the objects of its class that are alive.
    struct Receipt {
        explicit Receipt(int& count) : alive(&count) { ++*alive; }
        Receipt(Receipt&& other) noexcept : alive(other.alive) { ++*alive; }
        ~Receipt() { --*alive; }
        int* alive;
    };
    int alive = 0;
    const Injector injector;
    {
        auto ran = injector.run(Module(), Activation{}, [&alive] { return Receipt(alive); });
        REQUIRE(ran.has_value());
        // the one that the caller has
        CHECK_EQ(alive, 1);
    }
    CHECK_EQ(alive, 0);
    {
        const Module leaky = module(make<std::string>().from_resource(
            [] { return std::string("x"); }, [](std::string&) { throw std::runtime_error("boom"); }));
        auto ran = injector.run(leaky, Activation{}, [&alive](const std::string&) { return Receipt(alive); });
        REQUIRE(!ran.has_value());
        CHECK(std::holds_alternative<std::vector<ReleaseError>>(ran.error().cause));
        // the function made its value, and nobody received it
        CHECK_EQ(alive, 0);
    }
}

// ---- concurrency ----

// TestConcurrentUse, without its end: a locator may be read from several threads at once, and is
// closed by one.
TEST(plans_and_locators_are_used_from_several_threads_at_once) {
    constexpr int threads = 16;
    constexpr int rounds = 50;
    // every execution acquires a and b
    constexpr int resources = 2;
    Journal journal;
    const Module m = module(res(journal, "a", {}), res(journal, "b", {"a"}),
                            make<Service>().from<&provisioning::new_service>(),
                            make<Repository>().from([] { return PgRepo(""); }), make<Logger>().from_value(Logger{}));
    const Injector injector;
    const Plan plan = must_plan(injector, m, Activation{}, {str("b"), key_of<Service>()});
    auto shared = injector.produce(plan);
    REQUIRE(shared.has_value());
    std::atomic<int> failures = 0;
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                for (int i = 0; i < rounds; ++i) {
                    // one plan, many executions, at once
                    auto locator = injector.produce(plan);
                    if (!locator.has_value() || locator->find<Service>() == nullptr) {
                        ++failures;
                        continue;
                    }
                    // many readers of one locator, at once
                    if (shared->find<std::string>("b") == nullptr) {
                        ++failures;
                    }
                    if (!locator->close().empty()) {
                        ++failures;
                    }
                    // planning the same module at once
                    if (!injector.plan(m, Activation{}, {str("b")}).has_value()) {
                        ++failures;
                    }
                }
            });
        }
    }
    CHECK_EQ(failures.load(), 0);
    CHECK(shared->close().empty());
    CHECK(shared->close().empty());
    CHECK_EQ(journal.count("open "), resources * (threads * rounds + 1));
    CHECK_EQ(journal.count("close "), resources * (threads * rounds + 1));
}

// ---- the gate: a failure injected at every provider call ----

namespace {

using rig::Bind;
using rig::Fault;
using rig::Form;
using rig::Kind;
using rig::Mode;
using rig::Model;
using rig::Movable;
using rig::Node;
using rig::Pinned;
using rig::Rig;
using rig::Ticket;

// The axes that the bindings of generated modules are tagged with.
enum class X0 { v0, v1 };
enum class X1 { v0, v1, v2 };
enum class X2 { v0, v1 };

const std::vector<std::vector<Choice>>& generated_axes() {
    static const std::vector<std::vector<Choice>> axes{{X0::v0, X0::v1}, {X1::v0, X1::v1, X1::v2}, {X2::v0, X2::v1}};
    return axes;
}

// generated_key is the key of a name of a model: a set for the names of sets, a component
// otherwise.
Key generated_key(const Model& model, const std::string& name) {
    return model.is_set(name) ? key_of<Set<Node>>(name) : key_of<Node>(name);
}

// texts joins the texts of the elements of a set.
std::string texts(const Set<Node>& set) {
    std::string out;
    for (const Node& element : set) {
        if (!out.empty()) {
            out += ' ';
        }
        out += element.text();
    }
    return out;
}

// Received is what a provider found among its arguments.
struct Received {
    // self is the component that a modification modifies
    Node* self = nullptr;
};

// receive takes one argument of a provider: the component that a modification modifies is kept, a
// dependency is recorded as it is at that moment.
void receive(Rig&, Received& received, const std::string&, Node& self) { received.self = &self; }
void receive(Rig& rig, Received&, const std::string& key, const Node& dependency) {
    rig.observe(rig::Observation{key, &dependency, dependency.text()});
}
void receive(Rig& rig, Received&, const std::string& key, const Set<Node>& dependency) {
    rig.observe(rig::Observation{key, &dependency, texts(dependency)});
}

// Product makes what a provider returns for a component with a text.
template <class Result> struct Product;
template <> struct Product<Ticket> {
    static Ticket make(Rig&, const std::string&, std::string text) { return Ticket{std::move(text)}; }
};
template <> struct Product<Movable> {
    static Movable make(Rig& rig, const std::string& id, std::string text) { return Movable(rig, id, std::move(text)); }
};
template <> struct Product<std::unique_ptr<Pinned>> {
    static std::unique_ptr<Pinned> make(Rig& rig, const std::string& id, std::string text) {
        return std::make_unique<Pinned>(rig, id, std::move(text));
    }
};
template <> struct Product<std::shared_ptr<Pinned>> {
    static std::shared_ptr<Pinned> make(Rig& rig, const std::string& id, std::string text) {
        return std::make_shared<Pinned>(rig, id, std::move(text));
    }
};
template <> struct Product<Resource<Movable>> {
    static Resource<Movable> make(Rig& rig, const std::string& id, std::string text) {
        return Resource<Movable>{Movable(rig, id, std::move(text)), [&rig, id](Movable&) { rig.release(id); }};
    }
};

// Call is the provider of a binding of a generated module. Its parameters are, in this order: the
// component that a modification modifies, as a Node&; the first component among the dependencies
// of the binding, as a const Node&; the first set among them.
template <class Result, class... Params> struct Call {
    Rig* rig;
    std::string id;
    // keys has the name of the key of every parameter
    std::vector<std::string> keys;

    std::expected<Result, Fault> operator()(Params... params) const {
        if (std::optional<Fault> fault = rig->enter(id)) {
            return std::unexpected(std::move(*fault));
        }
        Received received;
        [[maybe_unused]] std::size_t at = 0;
        (receive(*rig, received, keys[at++], params), ...);
        if constexpr (std::is_void_v<Result>) {
            received.self->append(id);
            return {};
        } else {
            return Product<Result>::make(*rig, id, received.self == nullptr ? id : received.self->text() + "+" + id);
        }
    }
};

// Build is the second step of a provider in two steps: it makes, where the locator stores it, what
// cannot be moved there.
template <class Result> struct Build;
template <> struct Build<Pinned> {
    Rig* rig;
    std::string id;

    Pinned operator()(Ticket&& ticket) const { return Pinned(*rig, id, std::move(ticket.text)); }
};
template <> struct Build<Resource<Pinned>> {
    Rig* rig;
    std::string id;

    Resource<Pinned> operator()(Ticket&& ticket) const {
        const auto release = [target = rig, made = id](Pinned&) { target->release(made); };
        return {Pinned(*rig, id, std::move(ticket.text)), release};
    }
};

// provider_of makes the functoid of a binding whose provider returns a std::expected of Result.
// Self is Node& for a modification and nothing otherwise. The first component and the first set
// among the dependencies are passed to the provider; the others are only made before it runs.
template <class Result, class... Self> Functoid<Result> provider_of(Rig& rig, const Model& model, const Bind& bind) {
    std::optional<std::string> node;
    std::optional<std::string> set;
    Keys others;
    for (const std::string& dep : bind.deps) {
        if (model.is_set(dep) && !set.has_value()) {
            set = dep;
        } else if (!model.is_set(dep) && !node.has_value()) {
            node = dep;
        } else {
            others.push_back(generated_key(model, dep));
        }
    }
    std::vector<std::string> keys(sizeof...(Self), bind.key);
    const std::size_t first = keys.size();
    if (node.has_value()) {
        keys.push_back(*node);
    }
    if (set.has_value()) {
        keys.push_back(*set);
    }
    if (node.has_value() && set.has_value()) {
        return functoid(Call<Result, Self..., const Node&, const Set<Node>&>{&rig, bind.id, keys})
            .annotate_arg(first, *node)
            .annotate_arg(first + 1, *set)
            .add_dependencies(others);
    }
    if (node.has_value()) {
        return functoid(Call<Result, Self..., const Node&>{&rig, bind.id, keys})
            .annotate_arg(first, *node)
            .add_dependencies(others);
    }
    if (set.has_value()) {
        return functoid(Call<Result, Self..., const Set<Node>&>{&rig, bind.id, keys})
            .annotate_arg(first, *set)
            .add_dependencies(others);
    }
    return functoid(Call<Result, Self...>{&rig, bind.id, keys}).add_dependencies(others);
}

using Tags = std::span<const Choice>;

template <class Dsl> Dsl with_tags(const Dsl& dsl, Tags tags) {
    return tags.empty() ? dsl : with_tags(dsl.tagged(tags.front()), tags.subspan(1));
}

// Defined is one binding of a model as definitions of a module, and the one among them that runs
// its provider.
struct Defined {
    std::vector<Binding> definitions;
    Binding binding;
};

template <class X> Defined define(const Bind& bind, Tags tags, const Functoid<X>& provider) {
    if (bind.kind == Kind::modify) {
        const auto dsl = with_tags(modify<Node>().named(bind.key).by(provider), tags);
        return Defined{dsl.definitions(), dsl.definitions()[0]};
    }
    if constexpr (!std::is_void_v<X>) {
        if (bind.kind == Kind::element) {
            // the declaration of the set comes first
            const auto dsl = with_tags(many<Node>().named(bind.key).add(provider), tags);
            return Defined{dsl.definitions(), dsl.definitions()[1]};
        }
        const auto dsl = with_tags(make<Node>().named(bind.key).from(provider), tags);
        return Defined{dsl.definitions(), dsl.definitions()[0]};
    }
    throw std::logic_error("only a modification returns nothing: " + bind.id);
}

// define_as defines a binding in the form the model gives it.
template <class... Self> Defined define_as(Rig& rig, const Model& model, const Bind& bind, Tags tags) {
    switch (bind.form) {
    case Form::in_place:
        return define(bind, tags, provider_of<Ticket, Self...>(rig, model, bind).map(Build<Pinned>{&rig, bind.id}));
    case Form::value:
        return define(bind, tags, provider_of<Movable, Self...>(rig, model, bind));
    case Form::unique:
        return define(bind, tags, provider_of<std::unique_ptr<Pinned>, Self...>(rig, model, bind));
    case Form::shared:
        return define(bind, tags, provider_of<std::shared_ptr<Pinned>, Self...>(rig, model, bind));
    case Form::resource:
        return define(bind, tags, provider_of<Resource<Movable>, Self...>(rig, model, bind));
    case Form::pinned_resource:
        return define(bind, tags,
                      provider_of<Ticket, Self...>(rig, model, bind).map(Build<Resource<Pinned>>{&rig, bind.id}));
    case Form::acquired:
        if constexpr (sizeof...(Self) == 0) {
            if (bind.kind == Kind::make) {
                const auto release = [target = &rig, made = bind.id](Movable&) { target->release(made); };
                const auto dsl = with_tags(
                    make<Node>().named(bind.key).from_resource(provider_of<Movable>(rig, model, bind), release), tags);
                return Defined{dsl.definitions(), dsl.definitions()[0]};
            }
        }
        break;
    case Form::change:
        if constexpr (sizeof...(Self) != 0) {
            return define(bind, tags, provider_of<void, Self...>(rig, model, bind));
        }
        break;
    }
    throw std::logic_error("a binding in a form that its kind does not have: " + bind.id);
}

// Definitions is a list of bindings as something a module is made of.
struct Definitions {
    std::vector<Binding> list;

    const std::vector<Binding>& definitions() const { return list; }
};

// Built is a generated module and, for every binding of its model, the binding that runs its
// provider.
struct Built {
    Module module;
    std::vector<std::pair<Binding, const Bind*>> providers;

    const Bind& bind_of(const Binding& binding) const {
        for (const auto& [candidate, bind] : providers) {
            if (candidate == binding) {
                return *bind;
            }
        }
        throw std::logic_error("a binding that the model does not have: " + binding.to_string());
    }
};

// build makes the module of a model whose providers the rig drives. The model outlives the result.
Built build(const Model& model, Rig& rig) {
    Definitions all;
    Built built;
    for (const std::string& set : model.sets) {
        // a set without elements is still a set
        const std::vector<Binding> declaration = many<Node>().named(set).definitions();
        all.list.insert(all.list.end(), declaration.begin(), declaration.end());
    }
    for (const Bind& bind : model.binds) {
        std::vector<Choice> tags;
        for (const rig::Tag& tag : bind.tags) {
            tags.push_back(generated_axes()[static_cast<std::size_t>(tag.axis)][static_cast<std::size_t>(tag.choice)]);
        }
        const Defined defined =
            bind.kind == Kind::modify ? define_as<Node&>(rig, model, bind, tags) : define_as<>(rig, model, bind, tags);
        all.list.insert(all.list.end(), defined.definitions.begin(), defined.definitions.end());
        built.providers.emplace_back(defined.binding, &bind);
    }
    built.module = module(all);
    return built;
}

// activations_of lists the activations that choose on every axis that the model mentions.
std::vector<Activation> activations_of(const Model& model) {
    std::vector<std::vector<Choice>> partial{{}};
    for (int axis : model.axes()) {
        std::vector<std::vector<Choice>> next;
        for (const std::vector<Choice>& chosen : partial) {
            for (const Choice& choice : generated_axes()[static_cast<std::size_t>(axis)]) {
                next.push_back(chosen);
                next.back().push_back(choice);
            }
        }
        partial = std::move(next);
    }
    std::vector<Activation> out;
    for (std::vector<Choice>& chosen : partial) {
        out.push_back(Activation(std::move(chosen)));
    }
    return out;
}

// Op is one call of a provider in the execution of a plan.
struct Op {
    // key is the key of the step that the call belongs to
    Key key;
    Binding binding;
    const Bind* bind;
};

// ops_of lists the provider calls of a plan in their order: for every step the binding and then
// its modifications, or the elements.
std::vector<Op> ops_of(const Plan& plan, const Built& built) {
    std::vector<Op> out;
    for (const Step& step : plan.steps()) {
        std::vector<Binding> bindings;
        if (step.kind == StepKind::make) {
            bindings.push_back(*step.binding);
            bindings.insert(bindings.end(), step.modifications.begin(), step.modifications.end());
        } else if (step.kind == StepKind::set) {
            bindings = step.elements;
        }
        for (const Binding& binding : bindings) {
            out.push_back(Op{step.key, binding, &built.bind_of(binding)});
        }
    }
    return out;
}

// ran lists the events of the calls up to a number, none of which failed.
std::vector<std::string> ran(const std::vector<Op>& ops, std::size_t count) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < count; ++i) {
        out.push_back("run " + ops[i].bind->id);
    }
    return out;
}

// ended lists the events of the end of what the calls up to a number made: in the reverse order,
// every object is released, if it has a release function, and destroyed.
std::vector<std::string> ended(const std::vector<Op>& ops, std::size_t count) {
    std::vector<std::string> out;
    for (std::size_t i = count; i-- > 0;) {
        const Bind& bind = *ops[i].bind;
        if (bind.form == Form::change) {
            continue;
        }
        if (rig::releases(bind.form)) {
            out.push_back("rel " + bind.id);
        }
        out.push_back("del " + bind.id);
    }
    return out;
}

std::vector<std::string> concatenated(std::vector<std::string> first, const std::vector<std::string>& second) {
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

std::string joined(const std::vector<std::string>& parts) {
    std::string out;
    for (const std::string& part : parts) {
        out += part + "; ";
    }
    return out;
}

// Case names one execution in the messages of the checks, and ends the test at the first check
// that fails: the next thousand would say the same.
struct Case {
    std::string name;

    void expect(bool ok, const std::string& what) const {
        if (!::testing::check(ok, ok ? what : name + ": " + what)) {
            throw ::testing::Abort{};
        }
    }
};

// expect_release_errors checks the errors of ending what the calls up to a number made: none, or
// the one of the release function that was to fail, under the key of the step that acquired its
// object.
void expect_release_errors(const Case& here, const std::vector<ReleaseError>& errors, const std::vector<Op>& ops,
                           std::size_t count, const std::string& fail_release) {
    const Op* failing = nullptr;
    for (std::size_t i = 0; i < count; ++i) {
        if (ops[i].bind->id == fail_release) {
            failing = &ops[i];
        }
    }
    if (failing == nullptr) {
        here.expect(errors.empty(), "errors of releases that were not to fail");
        return;
    }
    here.expect(errors.size() == 1, "the failure of the release of " + fail_release + " was not reported once");
    here.expect(errors[0].key == failing->key, "the failed release is reported for " + errors[0].key.to_string());
    try {
        std::rethrow_exception(errors[0].exception);
    } catch (const rig::ReleaseFailure& thrown) {
        here.expect(thrown.id == fail_release, "the exception of another release function");
        here.expect(errors[0].message == thrown.what(), "the message is not that of the exception");
    }
}

// Tally counts what the test covered.
struct Tally {
    int plans = 0;
    int failures = 0;
    int failing_releases = 0;
    int cleanups_with_a_failing_release = 0;
    // seen counts the dependencies that providers received
    int seen = 0;
    // executed counts the provider calls of every kind of binding in every form
    std::map<std::pair<Kind, Form>, int> executed;
};

// execute_with_every_failure executes one plan of a generated module without a failure, and then
// with a failure at every provider call in turn.
void execute_with_every_failure(const Case& here, const Plan& plan, const Built& built, Rig& rig, rig::Random& random,
                                Tally& tally) {
    const Injector injector;
    const std::vector<Op> ops = ops_of(plan, built);
    std::string fail_release;

    // no failure: what the plan says is what is made, in its order
    {
        rig.start(Rig::never, Mode::none, "");
        auto produced = injector.produce(plan);
        here.expect(produced.has_value(), produced.has_value() ? "" : "failed: " + produced.error().to_string());
        Locator& locator = *produced;
        here.expect(rig.events() == ran(ops, ops.size()),
                    "ran " + joined(rig.events()) + "the plan lists " + joined(ran(ops, ops.size())));
        for (const Step& step : plan.steps()) {
            // the component is what the plan says: the binding and then its modifications, in
            // order; for a set, its elements in order
            std::string made;
            // the object under the key is what the last provider that made one made
            const Bind* maker = nullptr;
            for (const Op& op : ops) {
                if (op.key == step.key) {
                    made += (made.empty() ? "" : step.kind == StepKind::set ? " " : "+") + op.bind->id;
                    maker = op.bind->form == Form::change ? maker : op.bind;
                }
            }
            const std::string key = step.key.to_string();
            if (step.kind == StepKind::set) {
                const Set<Node>* set = locator.find<Set<Node>>(step.key.name);
                here.expect(set != nullptr, "no set for " + key);
                here.expect(texts(*set) == made, key + " has " + texts(*set) + ", planned " + made);
                for (const Node& element : *set) {
                    const bool placed = dynamic_cast<const rig::Ballast*>(&element) != nullptr;
                    here.expect(placed, "an element of " + key + " is misplaced");
                }
            } else {
                const Node* node = locator.find<Node>(step.key.name);
                here.expect(node != nullptr, "no component for " + key);
                here.expect(node->text() == made, key + " is " + node->text() + ", planned " + made);
                here.expect(dynamic_cast<const rig::Ballast*>(node) != nullptr, key + " is misplaced");
                const bool movable =
                    maker->form == Form::value || maker->form == Form::resource || maker->form == Form::acquired;
                here.expect(node->movable() == movable, key + " is not the object that " + maker->id + " made");
            }
        }
        for (const Op& op : ops) {
            ++tally.executed[{op.bind->kind, op.bind->form}];
        }
        tally.seen += static_cast<int>(rig.observations().size());
        // what a provider saw of a dependency is the component as the locator has it: the object
        // that the last modification left, with everything done to it
        for (const rig::Observation& seen : rig.observations()) {
            if (const Set<Node>* set = locator.find<Set<Node>>(seen.key); set != nullptr) {
                here.expect(seen.address == set && seen.text == texts(*set), "a provider saw another set " + seen.key);
            } else {
                const Node* node = locator.find<Node>(seen.key);
                here.expect(node != nullptr && seen.address == node && seen.text == node->text(),
                            "a provider saw " + seen.key + " as " + seen.text);
            }
        }

        // closing: everything ends in the reverse order, also when a release function throws
        std::vector<std::string> held;
        for (const Op& op : ops) {
            if (rig::releases(op.bind->form)) {
                held.push_back(op.bind->id);
            }
        }
        if (!held.empty()) {
            fail_release = held[static_cast<std::size_t>(random.below(static_cast<int>(held.size())))];
            ++tally.failing_releases;
        }
        rig.fail_release_of(fail_release);
        rig.forget_events();
        const std::vector<ReleaseError> errors = locator.close();
        here.expect(rig.events() == ended(ops, ops.size()),
                    "close did " + joined(rig.events()) + "expected " + joined(ended(ops, ops.size())));
        expect_release_errors(here, errors, ops, ops.size(), fail_release);
        here.expect(rig.alive() == 0, std::to_string(rig.alive()) + " objects are alive after close");
        here.expect(rig.defects().empty(), joined(rig.defects()));
    }

    // a failure at every call, as an error and as an exception
    for (std::size_t failing = 0; failing < ops.size(); ++failing) {
        for (const Mode mode : {Mode::error, Mode::exception}) {
            ++tally.failures;
            const Op& op = ops[failing];
            const Case at{here.name + ", " + op.bind->id + (mode == Mode::error ? " fails by an error" : " throws")};
            rig.start(static_cast<int>(failing), mode, fail_release);
            auto produced = injector.produce(plan);
            at.expect(!produced.has_value(), "provisioning succeeded");
            const ProvisioningError& error = produced.error();
            at.expect(error.key == op.key, "the error names the key " + error.key.to_string());
            at.expect(error.binding.has_value() && *error.binding == op.binding, "the error names another binding");
            if (mode == Mode::error) {
                const Fault* fault = std::any_cast<Fault>(&error.cause.error);
                at.expect(fault != nullptr && *fault == Fault{op.bind->id}, "the error value is not the one returned");
                at.expect(error.cause.exception == nullptr, "an exception is reported for an error value");
            } else {
                at.expect(!error.cause.error.has_value(), "an error value is reported for an exception");
                at.expect(error.cause.exception != nullptr, "no exception is reported");
                try {
                    std::rethrow_exception(error.cause.exception);
                } catch (const rig::Injected& thrown) {
                    at.expect(thrown.id == op.bind->id, "the exception of another provider");
                    at.expect(error.cause.message == thrown.what(), "the message is not that of the exception");
                }
            }
            // everything that was made before the failure, and nothing else, ended in the reverse
            // order, and nothing ran after the failure
            const std::vector<std::string> expected = concatenated(ran(ops, failing), ended(ops, failing));
            at.expect(rig.events() == expected, "did " + joined(rig.events()) + "expected " + joined(expected));
            at.expect(rig.calls() == static_cast<int>(failing) + 1, std::to_string(rig.calls()) + " providers ran");
            at.expect(rig.alive() == 0, std::to_string(rig.alive()) + " objects are alive after the failure");
            at.expect(rig.defects().empty(), joined(rig.defects()));
            expect_release_errors(at, error.cleanup, ops, failing, fail_release);
            tally.cleanups_with_a_failing_release += error.cleanup.empty() ? 0 : 1;
        }
    }
}

}  // namespace

// TestFailureAtEveryOperation: the gate of provisioning. For generated modules and every
// activation under which they can be planned, every call of a provider is made to fail in turn, by
// an error and by an exception. Each time the error names the key and the binding, everything that
// was made before the failure, and nothing else, is released and destroyed, once and in the
// reverse order, and nothing runs after the failure. The same is checked for closing a locator,
// with a release function that throws.
TEST(a_failure_at_every_provider_call_leaves_nothing_behind) {
    constexpr std::uint32_t seeds[] = {5, 17, 742, 2026};
    constexpr int models_per_seed = 24;
    // what the generated modules must amount to, lest the test lose its subject
    constexpr int least_plans = 370;
    constexpr int least_failures = 2700;
    constexpr int least_failing_releases = 250;
    constexpr int least_failing_cleanups = 800;
    constexpr int least_dependencies_seen = 750;
    constexpr int least_calls_of_each_form = 10;
    std::vector<int> axis_sizes;
    for (const std::vector<Choice>& axis : generated_axes()) {
        axis_sizes.push_back(static_cast<int>(axis.size()));
    }
    const Injector injector;
    Tally tally;
    for (const std::uint32_t seed : seeds) {
        rig::Random random(seed);
        for (int number = 0; number < models_per_seed; ++number) {
            const Model model = rig::generate(random, axis_sizes);
            Rig rig;
            const Built built = build(model, rig);
            const Case generated{"model " + std::to_string(number) + " of seed " + std::to_string(seed)};
            generated.expect(built.module.validate().empty(), "the generated module has definition errors");
            Keys wanted;
            for (const std::string& root : model.roots) {
                wanted.push_back(generated_key(model, root));
            }
            for (const Activation& activation : activations_of(model)) {
                auto plan = injector.plan(built.module, activation, wanted);
                if (!plan.has_value()) {
                    // two alternatives of a key may both apply
                    continue;
                }
                ++tally.plans;
                const Case planned{generated.name + " under " + activation.to_string()};
                execute_with_every_failure(planned, *plan, built, rig, random, tally);
            }
        }
    }
    CHECK(tally.plans >= least_plans);
    CHECK(tally.failures >= least_failures);
    CHECK(tally.failing_releases >= least_failing_releases);
    CHECK(tally.cleanups_with_a_failing_release >= least_failing_cleanups);
    CHECK(tally.seen >= least_dependencies_seen);
    // every kind of binding ran in every form it can have
    int rarest = tally.executed[{Kind::modify, Form::change}];
    const auto least_of = [&](Kind kind, std::span<const Form> forms) {
        for (const Form form : forms) {
            rarest = std::min(rarest, tally.executed[{kind, form}]);
        }
    };
    least_of(Kind::make, rig::made_forms);
    least_of(Kind::element, rig::element_forms);
    least_of(Kind::modify, rig::replacement_forms);
    CHECK(rarest >= least_calls_of_each_form);
    std::fprintf(stderr, "    %d plans, %d injected failures, %d plans and %d cleanups with a failing release,\n",
                 tally.plans, tally.failures, tally.failing_releases, tally.cleanups_with_a_failing_release);
    std::fprintf(stderr, "    %d dependencies seen, at least %d calls of each form\n", tally.seen, rarest);
}
