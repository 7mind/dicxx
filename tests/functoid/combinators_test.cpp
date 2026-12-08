// Functoids compose: the composition declares everything its parts need, and runs them with the
// arguments that belong to each.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/functoid.hpp"
#include "functoid/call.hpp"
#include "functoid/fixtures.hpp"

using dicxx::constructor;
using dicxx::functoid;
using dicxx::identity;
using dicxx::Key;
using dicxx::key_of;
using dicxx::Param;
using dicxx::ParamKind;
using dicxx::pure;
using support::Called;

namespace {

// Tracked counts how many objects of it are alive, so that a test can tell whether the
// intermediate values of a composition are destroyed, each once.
struct Tracked {
    static inline int alive = 0;
    int value;
    explicit Tracked(int v) : value(v) { ++alive; }
    Tracked(const Tracked& other) : value(other.value) { ++alive; }
    Tracked(Tracked&& other) noexcept : value(other.value) { ++alive; }
    ~Tracked() { --alive; }
};

// declared_add is fixtures::add as its declaration describes it: the second parameter is named
// "rhs". Static reflection reads that from the declaration; without it annotate_arg says it.
constexpr auto declared_add() {
#if DICXX_REFLECTION
    return functoid<&fixtures::add>();
#else
    return functoid<&fixtures::add>().annotate_arg(1, "rhs");
#endif
}

std::vector<Key> keys_of(const dicxx::Provider& provider) {
    std::vector<Key> out;
    for (const Param& p : provider.params()) {
        out.push_back(p.key);
    }
    return out;
}

}  // namespace

TEST(pure_produces_a_copy_on_every_run) {
    auto f = pure(std::string("hello"));
    static_assert(std::is_same_v<decltype(f), dicxx::Functoid<std::string>>);
    CHECK(f.provider().params().empty());
    Called first(f, {});
    Called second(f, {});
    REQUIRE(first.ok() && second.ok());
    first.value() += " world";
    CHECK_EQ(second.value(), "hello");
}

TEST(identity_summons_a_component_by_reference) {
    auto f = identity<fixtures::Logger>();
    static_assert(std::is_same_v<decltype(f), dicxx::Functoid<fixtures::Logger&>>);
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<fixtures::Logger>()}));
    fixtures::Logger log;
    Called run(f, {&log});
    REQUIRE(run.ok());
    CHECK(run.value() == &log);

    auto named = identity<fixtures::Logger>("audit");
    CHECK(keys_of(named.provider()) == std::vector<Key>({key_of<fixtures::Logger>("audit")}));
}

TEST(reference_refers_to_an_object_that_lives_elsewhere) {
    fixtures::Logger external;
    auto f = dicxx::reference(external);
    static_assert(std::is_same_v<decltype(f), dicxx::Functoid<fixtures::Logger&>>);
    Called run(f, {});
    REQUIRE(run.ok());
    CHECK(run.value() == &external);
}

TEST(map_transforms_the_value_and_keeps_the_dependencies) {
    auto database = constructor<fixtures::Database>();
    auto length = database.map([](fixtures::Database&& db) { return db.url().size(); });
    static_assert(std::is_same_v<decltype(length), dicxx::Functoid<std::size_t>>);
    CHECK(length.provider().params() == database.provider().params());
    CHECK(length.provider().result() == dicxx::type_id<std::size_t>());

    fixtures::Logger log;
    std::string url = "postgres";
    fixtures::Config config;
    Called run(length, {&log, &url, &config});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), std::size_t{8});
}

TEST(map_of_a_reference_receives_the_reference) {
    auto renamed = identity<fixtures::Logger>().map([](fixtures::Logger& log) -> fixtures::Logger& {
        log.prefix = "renamed";
        return log;
    });
    static_assert(std::is_same_v<decltype(renamed), dicxx::Functoid<fixtures::Logger&>>);
    fixtures::Logger log;
    Called run(renamed, {&log});
    REQUIRE(run.ok());
    CHECK(run.value() == &log);
    CHECK_EQ(log.prefix, "renamed");
}

TEST(map_with_a_function_that_can_fail) {
    auto checked = pure(5).map([](int&& n) -> std::expected<std::string, std::string> {
        if (n > 3) {
            return std::unexpected("too large");
        }
        return std::to_string(n);
    });
    static_assert(std::is_same_v<decltype(checked), dicxx::Functoid<std::string>>);
    Called run(checked, {});
    CHECK(!run.ok());
    CHECK_EQ(run.failure().message, "too large");
}

TEST(a_failure_of_the_inner_functoid_ends_the_composition) {
    int calls = 0;
    auto f = functoid<&fixtures::load_config>().map([&calls](fixtures::Config&& c) {
        ++calls;
        return c.port;
    });
    int port = 0;
    Called run(f, {&port});
    CHECK(!run.ok());
    CHECK_EQ(run.failure().message, "the port must be positive");
    CHECK_EQ(calls, 0);
}

TEST(map2_gives_each_part_its_own_arguments) {
    // the parts have different signatures: a free function of three parameters and a closure of two
    auto sum = declared_add();
    auto scaled = functoid([](fixtures::Config& config, long factor) { return config.port * factor; });
    auto both = sum.map2(scaled, [](int&& a, long&& b) { return std::to_string(a) + "/" + std::to_string(b); });
    static_assert(std::is_same_v<decltype(both), dicxx::Functoid<std::string>>);
    CHECK(keys_of(both.provider()) == std::vector<Key>({key_of<int>(), key_of<int>("rhs"), key_of<fixtures::Logger>(),
                                                        key_of<fixtures::Config>(), key_of<long>()}));
    CHECK_EQ(both.provider().name(), "fixtures::add & " + std::string(scaled.provider().name()));

    int a = 1;
    int b = 2;
    fixtures::Logger log;
    fixtures::Config config{10};
    long factor = 7;
    Called run(both, {&a, &b, &log, &config, &factor});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), "6/70");
}

TEST(map2_of_a_functoid_with_itself_runs_it_twice) {
    int runs = 0;
    auto counter = functoid([&runs] { return ++runs; });
    auto twice = counter.map2(counter, [](int&& a, int&& b) { return a * 10 + b; });
    Called run(twice, {});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 12);
    CHECK_EQ(runs, 2);
}

TEST(added_dependencies_keep_their_positions_in_a_composition) {
    // the first part has a dependency that is not passed to it; the second still gets its own argument
    auto first = functoid([](int a) { return a; }).add_dependency<fixtures::Logger>();
    auto second = functoid([](long b) { return b; });
    auto both = first.map2(second, [](int&& a, long&& b) { return a + b; });
    CHECK(both.provider().params() == std::vector<Param>({Param{key_of<int>(), ParamKind::dependency},
                                                          Param{key_of<fixtures::Logger>(), ParamKind::unused},
                                                          Param{key_of<long>(), ParamKind::dependency}}));
    int a = 3;
    long b = 4;
    // the entry of an unused parameter is not read
    Called run(both, {&a, nullptr, &b});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 7L);
}

TEST(zip_pairs_values_and_references) {
    auto pair = pure(std::string("left")).zip(identity<fixtures::Logger>());
    static_assert(std::is_same_v<decltype(pair), dicxx::Functoid<std::pair<std::string, fixtures::Logger&>>>);
    fixtures::Logger log;
    Called run(pair, {&log});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().first, "left");
    CHECK(&run.value().second == &log);
}

TEST(ap_applies_a_produced_function_to_a_produced_value) {
    auto make_adder = functoid([](fixtures::Config& config) {
        return std::function<int(int)>([port = config.port](int x) { return x + port; });
    });
    auto applied = make_adder.ap(pure(1));
    static_assert(std::is_same_v<decltype(applied), dicxx::Functoid<int>>);
    CHECK(keys_of(applied.provider()) == std::vector<Key>({key_of<fixtures::Config>()}));
    fixtures::Config config{100};
    Called run(applied, {&config});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 101);
}

TEST(flat_ap_post_processes_a_value_with_further_components) {
    // the function comes from a functoid that declares the logger as its own dependency
    auto decorate = functoid([](fixtures::Logger& log) {
        return std::function<std::string(std::string)>([&log](std::string text) {
            ++log.lines;
            return log.prefix + ": " + text;
        });
    });
    auto decorated = pure(std::string("started")).flat_ap(decorate);
    static_assert(std::is_same_v<decltype(decorated), dicxx::Functoid<std::string>>);
    CHECK(keys_of(decorated.provider()) == std::vector<Key>({key_of<fixtures::Logger>()}));
    fixtures::Logger log;
    Called run(decorated, {&log});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), "log: started");
    CHECK_EQ(log.lines, 1);
}

TEST(add_dependency_declares_what_is_not_passed) {
    auto f = pure(1).add_dependency<fixtures::Logger>().add_dependency<fixtures::Config>("main");
    CHECK(f.provider().params() == std::vector<Param>({Param{key_of<fixtures::Logger>(), ParamKind::unused},
                                                       Param{key_of<fixtures::Config>("main"), ParamKind::unused}}));
    CHECK_EQ(f.provider().to_string(), "value(+fixtures::Logger, +fixtures::Config@main) -> int");
    Called run(f, {nullptr, nullptr});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 1);
}

TEST(annotate_arg_names_a_parameter_by_position) {
    auto f = functoid(&fixtures::add).annotate_arg(0, "lhs").annotate_arg(2, "audit");
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<int>("lhs"), key_of<int>(), key_of<fixtures::Logger>("audit")}));
    CHECK(f.provider().defects().empty());
}

TEST(annotate_type_names_the_only_parameter_of_a_type) {
    auto f = functoid(&fixtures::add).annotate_type<fixtures::Logger>("audit");
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<int>(), key_of<int>(), key_of<fixtures::Logger>("audit")}));
    CHECK(f.provider().defects().empty());
}

// add takes two ints, one of which its declaration names "rhs": every unnamed one is named on
// request, and the one that has a name keeps it.
TEST(annotate_all_names_every_unnamed_parameter_of_a_type) {
    auto f = declared_add().annotate_all<int>("operand");
    CHECK(keys_of(f.provider()) ==
          std::vector<Key>({key_of<int>("operand"), key_of<int>("rhs"), key_of<fixtures::Logger>()}));
    CHECK(f.provider().defects().empty());

    auto both = functoid(&fixtures::add).annotate_all<int>("operand");
    CHECK(keys_of(both.provider()) ==
          std::vector<Key>({key_of<int>("operand"), key_of<int>("operand"), key_of<fixtures::Logger>()}));
    // both arguments are the one named component
    int operand = 20;
    fixtures::Logger log;
    Called called(both, {&operand, &operand, &log});
    REQUIRE(called.ok());
    CHECK_EQ(called.value(), 40 + static_cast<int>(log.prefix.size()));

    // a type that no unnamed parameter takes
    auto none = functoid(&fixtures::add).annotate_all<fixtures::Config>("x");
    REQUIRE_EQ(none.provider().defects().size(), std::size_t{1});
    CHECK(none.provider().defects()[0].ends_with("has no unnamed parameter of type fixtures::Config"));
}

TEST(a_wrong_annotation_is_a_defect_of_the_functoid_and_changes_nothing) {
    auto base = functoid(&fixtures::add);

    auto out_of_range = base.annotate_arg(3, "x");
    REQUIRE_EQ(out_of_range.provider().defects().size(), std::size_t{1});
    CHECK(out_of_range.provider().defects()[0].ends_with("has no parameter 3 (it has 3)"));
    CHECK(out_of_range.provider().params() == base.provider().params());

    auto empty_name = base.annotate_arg(0, "");
    REQUIRE_EQ(empty_name.provider().defects().size(), std::size_t{1});
    CHECK_EQ(empty_name.provider().defects()[0], "a dependency name must not be empty");

    // two parameters take an int: the type does not say which
    auto ambiguous = base.annotate_type<int>("x");
    REQUIRE_EQ(ambiguous.provider().defects().size(), std::size_t{1});
    CHECK(ambiguous.provider().defects()[0].ends_with(
        "has 2 unnamed parameters of type int, expected exactly one: annotate by position"));

    auto absent = base.annotate_type<fixtures::Config>("x");
    REQUIRE_EQ(absent.provider().defects().size(), std::size_t{1});
    CHECK(absent.provider().defects()[0].ends_with(
        "has 0 unnamed parameters of type fixtures::Config, expected exactly one: annotate by position"));

    auto added = pure(1).add_dependency<fixtures::Logger>().annotate_arg(0, "x");
    REQUIRE_EQ(added.provider().defects().size(), std::size_t{1});
    CHECK(added.provider().defects()[0].ends_with("is an added dependency: name its key instead"));

    // the receiver is a value: it has no defect
    CHECK(base.provider().defects().empty());
}

TEST(defects_survive_composition) {
    auto broken = functoid(&fixtures::add).annotate_arg(9, "x");
    auto mapped = broken.map([](int&& n) { return n + 1; });
    CHECK_EQ(mapped.provider().defects().size(), std::size_t{1});
    auto zipped = pure(1).zip(broken);
    CHECK_EQ(zipped.provider().defects().size(), std::size_t{1});
    auto both = broken.zip(broken);
    CHECK_EQ(both.provider().defects().size(), std::size_t{2});
}

TEST(intermediate_values_are_destroyed_once) {
    REQUIRE_EQ(Tracked::alive, 0);
    auto left = functoid([] { return Tracked(1); });
    auto right = functoid([](int n) -> std::expected<Tracked, std::string> {
        if (n < 0) {
            return std::unexpected("negative");
        }
        return Tracked(n);
    });
    auto sum = left.map2(right, [](Tracked&& a, Tracked&& b) { return a.value + b.value; });

    int n = 4;
    {
        Called run(sum, {&n});
        REQUIRE(run.ok());
        CHECK_EQ(run.value(), 5);
        // both intermediate values are gone when the composition returns
        CHECK_EQ(Tracked::alive, 0);
    }

    n = -1;
    {
        // the second part fails after the first produced: its value must not leak
        Called run(sum, {&n});
        CHECK(!run.ok());
        CHECK_EQ(Tracked::alive, 0);
    }

    auto thrower = left.map([](Tracked&&) -> int { throw std::runtime_error("failed after the value was made"); });
    bool thrown = false;
    try {
        Called run(thrower, {});
    } catch (const std::runtime_error&) {
        thrown = true;
    }
    CHECK(thrown);
    CHECK_EQ(Tracked::alive, 0);

    auto kept = left.map([](Tracked&& t) { return Tracked(t.value + 1); });
    {
        Called run(kept, {});
        REQUIRE(run.ok());
        CHECK_EQ(run.value().value, 2);
        CHECK_EQ(Tracked::alive, 1);  // only the result
    }
    CHECK_EQ(Tracked::alive, 0);
}
