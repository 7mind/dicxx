// What docs/reflection.md and docs/ownership.md show as code, compiled and run, so that the
// documents cannot promise what the library does not do.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <iostream>
#include <memory>
#include <string>

#include "dicxx/dicxx.hpp"

namespace docs {

struct Config {
    int port = 80;
};
struct Logger {
    std::string prefix = "log";
};
struct Database {
    std::string dsn;
};

// docs/reflection.md, "Names of dependencies". Without static reflection the class names the
// parameter with the member alias dicxx_inject.
struct Replication {
#if DICXX_REFLECTION
    Replication(Database& primary, [[=dicxx::named("replica")]] Database& replica) : from(&primary), to(&replica) {}
#else
    using dicxx_inject = void(Database&, dicxx::NamedParameter<Database&, "replica">);
    Replication(Database& primary, Database& replica) : from(&primary), to(&replica) {}
#endif
    Database* from;
    Database* to;
};
// the same class, written without the library
struct PlainReplication {
    PlainReplication(Database& primary, Database& replica) : from(&primary), to(&replica) {}
    Database* from;
    Database* to;
};
struct Summary {
    Summary(const std::string& title, int pages) : title(title), pages(pages) {}
    std::string title;
    int pages;
};

// docs/reflection.md, "Which constructor"
struct Server {
    Server(const Config& config, Logger& logger) : port(config.port), how("config and logger") { logger.prefix += "!"; }
    Server(const Config& config, int port_offset) : port(config.port + port_offset), how("config and offset") {}
    int port;
    std::string how;
};
inline Server make_server(const Config& config) { return Server(config, 1000); }

// one ordinary constructor and a constructor template: the template is no candidate
struct WithTemplate {
#if !DICXX_REFLECTION
    // without static reflection no constructor is read beside a template that takes any argument
    using dicxx_inject = void(const Config&);
#endif
    explicit WithTemplate(const Config& config) : port(config.port) {}
    template <class Anything> WithTemplate(const Anything&, int) : port(-1) {}
    int port;
};

// only a friend can construct it
class Guarded {
  public:
    int value() const { return value_; }

  private:
    explicit Guarded(int value) : value_(value) {}
    friend Guarded make_guarded(const Config& config);
    int value_;
};
inline Guarded make_guarded(const Config& config) { return Guarded(config.port); }

// a parameter with a default argument is a dependency like any other
struct Defaulted {
    explicit Defaulted(int retries = 3) : retries(retries) {}
    int retries;
};

struct Clock {
    int now() const { return 12; }
};

struct Repository {
    virtual ~Repository() = default;
    virtual std::string kind() const = 0;
};
struct Postgres : Repository {
    explicit Postgres(const Config& config) : port(config.port) {}
    std::string kind() const override { return "postgres:" + std::to_string(port); }
    int port;
};
// Migrations has no parameter, and must be made after the repository all the same
struct Migrations {
    Migrations() { ++made; }
    static inline int made = 0;
};

}  // namespace docs

namespace {

using namespace dicxx;
using namespace docs;

template <class T> std::string error_of(const std::expected<T, PlanningError>& planned) {
    return planned.has_value() ? std::string() : planned.error().to_string();
}

}  // namespace

TEST(names_come_from_the_declaration_or_from_outside) {
    const Module databases = module(make<Database>().from_value(Database{"primary"}),
                                    make<Database>().named("replica").from_value(Database{"replica"}),
                                    make<std::string>().named("title").from_value(std::string("Annual")),
                                    make<int>().from_value(12));
    // on the declaration
    auto annotated = Injector().run(module(databases, make<Replication>()), Activation{},
                                    [](Replication& r) { return r.from->dsn + ">" + r.to->dsn; });
    REQUIRE(annotated.has_value());
    CHECK_EQ(*annotated, "primary>replica");
    // from outside, by position
    auto by_position = Injector().run(module(databases, make<PlainReplication>().annotate_arg(1, "replica")), Activation{},
                                      [](PlainReplication& r) { return r.from->dsn + ">" + r.to->dsn; });
    REQUIRE(by_position.has_value());
    CHECK_EQ(*by_position, "primary>replica");
    // from outside, by type
    auto by_type = Injector().run(module(databases, make<Summary>().annotate_type<std::string>("title")), Activation{},
                                  [](Summary& r) { return r.title + ":" + std::to_string(r.pages); });
    REQUIRE(by_type.has_value());
    CHECK_EQ(*by_type, "Annual:12");
}

TEST(a_constructor_is_named_when_the_rule_does_not_choose) {
    const Module base = module(make<Config>().from_value(Config{8000}), make<Logger>().from([] { return Logger{}; }));
    auto by_types = Injector().run(module(base, make<Server>().from(constructor_with<Server, const Config&, Logger&>())),
                                   Activation{}, [](Server& s) { return s.how; });
    REQUIRE(by_types.has_value());
    CHECK_EQ(*by_types, "config and logger");
    auto by_function = Injector().run(module(base, make<Server>().from<&make_server>()), Activation{},
                                      [](Server& s) { return s.port; });
    REQUIRE(by_function.has_value());
    CHECK_EQ(*by_function, 9000);
    auto by_closure = Injector().run(module(base, make<Server>().from([](const Config& c) { return Server(c, 8080); })),
                                     Activation{}, [](Server& s) { return s.port; });
    REQUIRE(by_closure.has_value());
    CHECK_EQ(*by_closure, 16080);
}

TEST(where_reflection_ends) {
    const Module base = module(make<Config>().from_value(Config{8000}));
    // a constructor template is no candidate: the ordinary constructor is the only one
    auto ordinary = Injector().run(module(base, make<WithTemplate>()), Activation{}, [](WithTemplate& w) { return w.port; });
    REQUIRE(ordinary.has_value());
    CHECK_EQ(*ordinary, 8000);
    // a class that only a friend constructs
    auto guarded = Injector().run(module(base, make<Guarded>().from<&make_guarded>()), Activation{},
                                  [](Guarded& g) { return g.value(); });
    REQUIRE(guarded.has_value());
    CHECK_EQ(*guarded, 8000);
    // a member function, through a closure
    auto member = Injector().run(module(make<Clock>(), make<int>().from([](const Clock& clock) { return clock.now(); })),
                                 Activation{}, [](int& now) { return now; });
    REQUIRE(member.has_value());
    CHECK_EQ(*member, 12);
    // a default argument is not used: the parameter is a dependency, and without a binding it is missing
#if DICXX_REFLECTION
    const auto defaulted = make<Defaulted>();
#else
    // Without static reflection a constructor with a default argument looks like two constructors:
    // the class can be made from no argument and from one. Its definition names the one to use.
    const auto defaulted = make<Defaulted>().from(constructor_with<Defaulted, int>());
#endif
    const auto missing = plan(module(defaulted), Activation{}, roots<Defaulted>());
    CHECK(error_of(missing).find("missing binding: int") != std::string::npos);
    auto bound = Injector().run(module(defaulted, make<int>().from_value(7)), Activation{},
                                [](Defaulted& d) { return d.retries; });
    REQUIRE(bound.has_value());
    CHECK_EQ(*bound, 7);
}

TEST(a_borrowed_object_is_not_destroyed_and_a_shared_pointer_is_its_own_component) {
    // docs/ownership.md: from_reference borrows
    const Module logging = module(make<std::ostream>().from_reference(std::cout));
    auto borrowed = Injector().run(logging, Activation{}, [](std::ostream& out) { return &out == &std::cout; });
    REQUIRE(borrowed.has_value());
    CHECK(*borrowed);

    // a parameter of type std::shared_ptr<T> asks for the component of that type, not for the T
    const Module shared = module(make<std::shared_ptr<Config>>().from([] { return std::make_shared<Config>(Config{1}); }));
    auto count = Injector().run(shared, Activation{}, [](std::shared_ptr<Config> config) { return config.use_count(); });
    REQUIRE(count.has_value());
    CHECK_EQ(*count, 2L);
    const auto no_plain = plan(shared, Activation{}, roots<Config>());
    CHECK(error_of(no_plain).find("missing binding: docs::Config") != std::string::npos);
}

TEST(a_modification_that_returns_a_value_replaces_the_component) {
    // docs/ownership.md, "Modifications": in place, and by replacement
    const Module m = module(make<Logger>().from([] { return Logger{}; }),
                            modify<Logger>().by([](Logger& log) { log.prefix += "+"; }),
                            modify<Logger>().by([](Logger& log) { return Logger{"[" + log.prefix + "]"}; }));
    auto prefix = Injector().run(m, Activation{}, [](Logger& log) { return log.prefix; });
    REQUIRE(prefix.has_value());
    CHECK_EQ(*prefix, "[log+]");
}

TEST(a_definition_by_the_class_itself_takes_what_a_bound_one_takes) {
    // an alias and a further dependency, without from<...>() in between
    const Module m = module(make<Config>().from_value(Config{5432}), make<Postgres>().aliased<Repository>(),
                            make<Migrations>().add_dependency<Postgres>());
    const auto planned = plan(m, Activation{}, roots<Repository, Migrations>());
    REQUIRE_EQ(error_of(planned), "");
    // the repository comes before what was declared to need it
    std::vector<std::string> order;
    for (const Step& step : planned->steps()) {
        order.push_back(step.key.to_string());
    }
    const auto at = [&](std::string_view key) { return std::ranges::find(order, key) - order.begin(); };
    CHECK(at("docs::Postgres") < at("docs::Migrations"));
    const auto locator = Injector().produce(*planned);
    REQUIRE(locator.has_value());
    CHECK_EQ(locator->get<Repository>().kind(), "postgres:5432");
    CHECK(&locator->get<Repository>() == &locator->get<Postgres>());
}
