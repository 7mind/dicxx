// Assisted injection: a factory is a function that the locator makes; its caller supplies some
// parameters of the constructor, components the rest. After TestFactory of Gore's functoid_test.go.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "dicxx/factory.hpp"

namespace {

using namespace dicxx;

struct Logger {
    std::string prefix;
};
struct Repository {
    virtual ~Repository() = default;
    virtual std::string get(int id) const = 0;
};
struct PostgresRepository : Repository {
    std::string dsn = "d";
    std::string get(int id) const override { return dsn + "/" + std::to_string(id); }
};

struct Widget {
    Widget(Repository& r, int s, std::string n, const Logger* log) : repo(&r), size(s), name(log->prefix + n) {}
    Repository* repo;
    int size;
    std::string name;
};
using WidgetFactory = std::function<Widget(int size, std::string name)>;

struct Range {
    int lo;
    int hi;
};

struct Dsn {
    std::string value;
};
std::expected<PostgresRepository, std::string> open(Dsn dsn) {
    if (dsn.value.empty()) {
        return std::unexpected("an empty dsn");
    }
    PostgresRepository repository;
    repository.dsn = dsn.value;
    return repository;
}

// Label is an aggregate: the factory fills its members. One of them has a name: from an
// annotation, and without static reflection from the member alias dicxx_inject.
struct Label {
    Logger& log;
#if DICXX_REFLECTION
    [[=dicxx::named("printer")]] const std::string& printer;
#else
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<const std::string&, "printer">, int);
    const std::string& printer;
#endif
    int number;
};

std::vector<Key> keys_of(const Provider& provider) {
    std::vector<Key> out;
    for (const Param& p : provider.params()) {
        out.push_back(p.key);
    }
    return out;
}

// the description of a factory is constexpr data like that of every functoid
constexpr bool only_components_are_dependencies() {
    auto f = factory_of<Widget(int, std::string), Widget>();
    return f.provider().params().size() == 2 && f.provider().params()[0].key == key_of<Repository>() &&
           f.provider().params()[1].key == key_of<Logger>() && f.provider().result() == type_id<WidgetFactory>();
}
static_assert(only_components_are_dependencies());

}  // namespace

TEST(only_the_parameters_the_caller_does_not_supply_are_dependencies) {
    auto f = factory_of<Widget(int, std::string), Widget>();
    static_assert(std::is_same_v<decltype(f), Functoid<WidgetFactory>>);
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<Repository>(), key_of<Logger>()}));
    CHECK(f.provider().name().starts_with("factory of "));
}

TEST(a_factory_makes_a_new_value_on_every_call_from_shared_components) {
    Module m = module(make<Repository>().from<PostgresRepository>(), make<Logger>().from_value(Logger{"w-"}),
                      make<WidgetFactory>().from(factory_of<Widget(int, std::string), Widget>()));
    auto locator = Injector().produce(plan(m, Activation{}, roots<WidgetFactory>()).value());
    REQUIRE(locator.has_value());
    const WidgetFactory& make_widget = locator->get<WidgetFactory>();
    Widget first = make_widget(1, "a");
    Widget second = make_widget(2, "b");
    CHECK_EQ(first.size, 1);
    CHECK_EQ(second.name, "w-b");
    // both widgets were given the one repository of the locator
    CHECK(first.repo == &locator->get<Repository>());
    CHECK(second.repo == first.repo);
}

TEST(a_factory_from_a_function_and_from_a_closure) {
    auto from_pointer = factory<std::expected<PostgresRepository, std::string>(Dsn)>(&open);
    CHECK(from_pointer.provider().params().empty());

    Module m = module(make<Logger>().from_value(Logger{"!"}),
#if DICXX_REFLECTION
                      make<std::function<std::string(int)>>().from(
                          factory<std::string(int)>([](int n, [[=dicxx::named("audit")]] const Logger& log) {
                              return std::to_string(n) + log.prefix;
                          })),
#else
                      // the parameter of a closure cannot be named where it is declared:
                      // annotate_arg names the one component of the factory
                      make<std::function<std::string(int)>>().from(
                          factory<std::string(int)>([](int n, const Logger& log) { return std::to_string(n) + log.prefix; })
                              .annotate_arg(0, "audit")),
#endif
                      make<Logger>().named("audit").from_value(Logger{"?"}),
                      make<std::function<std::expected<PostgresRepository, std::string>(Dsn)>>().from(from_pointer));
    auto locator = Injector().produce(
        plan(m, Activation{},
             {key_of<std::function<std::string(int)>>(), key_of<std::function<std::expected<PostgresRepository, std::string>(Dsn)>>()})
            .value());
    REQUIRE(locator.has_value());
    // the named parameter of the closure took the named component
    CHECK_EQ(locator->get<std::function<std::string(int)>>()(7), "7?");

    // a constructor that can fail behind a signature that can report it
    const auto& open_repository = locator->get<std::function<std::expected<PostgresRepository, std::string>(Dsn)>>();
    CHECK(!open_repository(Dsn{""}).has_value());
    auto opened = open_repository(Dsn{"x"});
    REQUIRE(opened.has_value());
    CHECK_EQ(opened->get(1), "x/1");
}

TEST(repeated_types_need_explicit_positions) {
    // parameter i of the signature feeds the constructor parameter at position i of assisted_at
    auto f = factory<Range(int hi, int lo)>([](int lo, const Logger&, int hi) { return Range{lo, hi}; }, assisted_at<2, 0>);
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<Logger>()}));
    Module m = module(make<Logger>().from_value(Logger{}), make<std::function<Range(int, int)>>().from(f));
    auto locator = Injector().produce(plan(m, Activation{}, roots<std::function<Range(int, int)>>()).value());
    REQUIRE(locator.has_value());
    Range range = locator->get<std::function<Range(int, int)>>()(9, 1);
    CHECK_EQ(range.lo, 1);
    CHECK_EQ(range.hi, 9);
}

TEST(a_factory_of_an_aggregate_fills_its_members) {
    Module m = module(make<Logger>().from_value(Logger{"log"}), make<std::string>().named("printer").from_value("laser"),
                      make<std::function<Label(int)>>().from(factory_of<Label(int), Label>()));
    auto locator = Injector().produce(plan(m, Activation{}, roots<std::function<Label(int)>>()).value());
    REQUIRE(locator.has_value());
    Label label = locator->get<std::function<Label(int)>>()(5);
    CHECK(&label.log == &locator->get<Logger>());
    CHECK(&label.printer == &locator->get<std::string>("printer"));
    CHECK_EQ(label.number, 5);
}

TEST(a_factory_is_planned_and_verified_like_any_component) {
    // nothing binds the repository: the factory cannot be made, and verification says so
    Module broken = module(make<Logger>().from_value(Logger{}),
                           make<WidgetFactory>().from(factory_of<Widget(int, std::string), Widget>()));
    Report report = verify(broken, Verification().roots<WidgetFactory>());
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK(report.failures[0].issue.kind == IssueKind::missing_binding);
    CHECK(report.failures[0].issue.key == key_of<Repository>());
}

namespace {

// Copied counts its copies.
struct Copied {
    Copied() = default;
    Copied(const Copied& other) : copies(other.copies + 1) { ++made; }
    int copies = 0;
    static inline int made = 0;
};
struct TakesACopy {
    TakesACopy(Copied copied, int id) : copies(copied.copies), id(id) {}
    int copies;
    int id;
};

}  // namespace

// Found by review: a component that the constructor takes by value was copied twice per call.
TEST(a_component_taken_by_value_is_copied_once_per_call) {
    using namespace dicxx;
    const Module m = module(make<Copied>().from([] { return Copied(); }),
                            make<std::function<TakesACopy(int)>>().from(factory_of<TakesACopy(int), TakesACopy>()));
    auto locator = Injector().produce(plan(m, Activation{}, roots<std::function<TakesACopy(int)>>()).value());
    REQUIRE(locator.has_value());
    const auto& make_one = locator->get<std::function<TakesACopy(int)>>();
    Copied::made = 0;
    const TakesACopy first = make_one(1);
    CHECK_EQ(first.copies, 1);
    CHECK_EQ(Copied::made, 1);
    const TakesACopy second = make_one(2);
    CHECK_EQ(second.copies, 1);
    CHECK_EQ(Copied::made, 2);
}
