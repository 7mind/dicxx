// The member alias dicxx_inject (dicxx/annotations.hpp): how a class says which constructor is
// called with components, and which components have names, without an annotation. Both frontends
// read it, and every case of this file means the same with and without static reflection, except
// where it says otherwise.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>
#include <vector>

#include "dicxx/functoid.hpp"
#include "functoid/call.hpp"

namespace app {

struct Config {
    int port = 8080;
};
struct Logger {
    int lines = 0;
};
struct Database {
    std::string url;
};

// Server has two constructors, and says which one receives components.
struct Server {
    using dicxx_inject = void(const Config&, Logger&);

    Server(const Config& config, Logger& log) : port(config.port), log(&log) {}
    explicit Server(int port) : port(port) {}

    int port;
    Logger* log = nullptr;
};

// Replication names two of its components.
struct Replication {
    using dicxx_inject = void(Database& primary, dicxx::NamedParameter<Database&, "replica"> replica,
                              dicxx::NamedParameter<int, "lag"> lag);

    Replication(Database& primary, Database& replica, int lag) : urls(primary.url + ">" + replica.url), lag(lag) {}
    Replication(Database& only) : urls(only.url) {}

    std::string urls;
    int lag = 0;
};

// The parameters of the alias are those of the constructor as it is declared: a copy, a pointer,
// a reference to a const object.
struct Forms {
    using dicxx_inject = void(Config, const Logger*, const std::string&, Database*);

    Forms(Config config, const Logger* log, const std::string& text, Database* database)
        : sum(config.port + log->lines + static_cast<int>(text.size() + database->url.size())) {}
    Forms() = default;

    int sum = 0;
};

// The result type of the alias says nothing, and neither does noexcept.
struct Loose {
    using dicxx_inject = int(Config&) noexcept;

    explicit Loose(Config& config) : port(config.port) {}
    Loose(Config& config, Logger&) : port(config.port) {}

    int port;
};

// A class that takes nothing says so.
struct Plain {
    using dicxx_inject = void();

    Plain() = default;
    explicit Plain(int number) : number(number) {}

    int number = 3;
};

// A constructor with a default argument: the alias has all of its parameters.
struct WithDefault {
    using dicxx_inject = void(Config&, int);

    explicit WithDefault(Config& config, int retries = 3) : sum(config.port + retries) {}

    int sum;
};

// In an aggregate the alias names no constructor: it repeats the types of the data members, and
// its use is to name components.
struct Wiring {
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<Database*, "replica">, Config, const int);

    Logger& log;
    Database* replica;
    Config config;
    const int limit;
};

// A derived class inherits the alias of its base, and declares its own when its constructor
// differs.
struct Monitored : Server {
    using dicxx_inject = void(const Config&, Logger&, dicxx::NamedParameter<int, "interval">);

    Monitored(const Config& config, Logger& log, int interval) : Server(config, log), interval(interval) {}

    int interval;
};
struct SameAsBase : Server {
    using Server::Server;
};

// An alias that names a constructor which the class inherits, and one that names what only a
// constructor template takes: the class has no constructor of its own with these parameters.
struct BaseOfDeclaring {
    explicit BaseOfDeclaring(Config& config) : port(config.port) {}
    int port;
};
struct DeclaresAnInheritedOne : BaseOfDeclaring {
    using dicxx_inject = void(Config&);
    using BaseOfDeclaring::BaseOfDeclaring;
};
struct DeclaresATemplate {
    using dicxx_inject = void(Config&);
    template <class T> explicit DeclaresATemplate(T&) {}
};

#if DICXX_REFLECTION
// With static reflection the alias comes before the annotation, and a name that the alias does
// not give is read from the parameter.
struct Annotated {
    using dicxx_inject = void(Config&, dicxx::NamedParameter<int, "retries">, Logger&);

    [[=dicxx::inject]] explicit Annotated(int port) : port(port) {}
    Annotated(Config& config, [[=dicxx::named("ignored")]] int retries, [[=dicxx::named("audit")]] Logger& log)
        : port(config.port + retries + log.lines) {}

    int port;
};
#else
// Without static reflection the class must be constructible from the parameters of the alias; that
// a constructor is declared with exactly these types cannot be seen. A default argument may then
// be left out.
struct ShorterThanDeclared {
    using dicxx_inject = void(Config&);

    explicit ShorterThanDeclared(Config& config, int retries = 3) : sum(config.port + retries) {}

    int sum;
};
#endif

}  // namespace app

namespace {

using dicxx::constructor;
using support::Called;

// how_made is how the library decided to make a T: both frontends decide, and each keeps the
// decision in its own way.
template <class T> constexpr dicxx::detail::Construction how_made() {
#if DICXX_REFLECTION
    return dicxx::detail::construction_of<T>.how;
#else
    return dicxx::detail::construction_of<T>;
#endif
}

// The alias decides for every class that has one, whatever else the class has: several
// constructors, a default argument, the data members of an aggregate.
static_assert(how_made<app::Server>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::Replication>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::Forms>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::Loose>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::Plain>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::WithDefault>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::Wiring>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::Monitored>() == dicxx::detail::Construction::declared);
// a class without the alias is made as before
static_assert(how_made<app::Config>() == dicxx::detail::Construction::aggregate);
// Found by review: the documents said that every class which the frontend without reflection
// reads otherwise compiles in both frontends once it declares the alias. The alias makes no
// constructor: with static reflection it names one that the class declares itself and that is no
// template; without, the class must just be constructible from the declared types.
#if DICXX_REFLECTION
static_assert(how_made<app::DeclaresAnInheritedOne>() == dicxx::detail::Construction::declared_constructor_missing);
static_assert(how_made<app::DeclaresATemplate>() == dicxx::detail::Construction::declared_constructor_missing);
#else
static_assert(how_made<app::DeclaresAnInheritedOne>() == dicxx::detail::Construction::declared);
static_assert(how_made<app::DeclaresATemplate>() == dicxx::detail::Construction::declared);
#endif

}  // namespace

TEST(the_alias_says_which_constructor_receives_components) {
    auto f = constructor<app::Server>();
    CHECK_EQ(f.provider().to_string(), "app::Server(app::Config, app::Logger) -> app::Server");
    app::Config config{5};
    app::Logger log;
    Called run(f, {&config, &log});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 5);
    CHECK(run.value().log == &log);
}

TEST(a_named_parameter_receives_the_component_of_that_name) {
    auto f = constructor<app::Replication>();
    CHECK_EQ(f.provider().to_string(),
             "app::Replication(app::Database, app::Database@replica, int@lag) -> app::Replication");
    app::Database primary{"a"};
    app::Database replica{"b"};
    int lag = 7;
    Called run(f, {&primary, &replica, &lag});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().urls, "a>b");
    CHECK_EQ(run.value().lag, 7);
    // a name that is given later comes on top, as on any functoid
    CHECK_EQ(f.annotate_arg(0, "primary").provider().to_string(),
             "app::Replication(app::Database@primary, app::Database@replica, int@lag) -> app::Replication");
}

TEST(the_parameters_of_the_alias_are_those_of_the_constructor) {
    auto f = constructor<app::Forms>();
    CHECK_EQ(f.provider().to_string(), "app::Forms(app::Config, app::Logger, std::string, app::Database) -> app::Forms");
    app::Config config{1};
    app::Logger log{2};
    std::string text = "abc";
    app::Database database{"dddd"};
    Called run(f, {&config, &log, &text, &database});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().sum, 10);

    Called loose(constructor<app::Loose>(), {&config});
    REQUIRE(loose.ok());
    CHECK_EQ(loose.value().port, 1);

    CHECK(constructor<app::Plain>().provider().params().empty());
    Called plain(constructor<app::Plain>(), {});
    REQUIRE(plain.ok());
    CHECK_EQ(plain.value().number, 3);

    int retries = 10;
    Called with_default(constructor<app::WithDefault>(), {&config, &retries});
    REQUIRE(with_default.ok());
    CHECK_EQ(with_default.value().sum, 11);
}

TEST(the_alias_of_an_aggregate_names_its_data_members) {
    static_assert(std::is_aggregate_v<app::Wiring>);
    auto f = constructor<app::Wiring>();
    CHECK_EQ(f.provider().to_string(), "app::Wiring(app::Logger, app::Database@replica, app::Config, int) -> app::Wiring");
    app::Logger log;
    app::Database replica{"r"};
    app::Config config{9};
    int limit = 4;
    Called run(f, {&log, &replica, &config, &limit});
    REQUIRE(run.ok());
    CHECK(&run.value().log == &log);
    CHECK(run.value().replica == &replica);
    CHECK_EQ(run.value().config.port, 9);
    CHECK_EQ(run.value().limit, 4);
}

TEST(a_derived_class_declares_its_own_alias_or_has_that_of_its_base) {
    auto own = constructor<app::Monitored>();
    CHECK_EQ(own.provider().to_string(), "app::Monitored(app::Config, app::Logger, int@interval) -> app::Monitored");
    app::Config config{5};
    app::Logger log;
    int interval = 30;
    Called run(own, {&config, &log, &interval});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 5);
    CHECK_EQ(run.value().interval, 30);

#if !DICXX_REFLECTION
    // The alias of the base names a constructor that the derived class inherits. Without static
    // reflection it is called; with it, an inherited constructor is none that the class declares.
    auto inherited = constructor<app::SameAsBase>();
    CHECK_EQ(inherited.provider().to_string(), "app::SameAsBase(app::Config, app::Logger) -> app::SameAsBase");
    Called same(inherited, {&config, &log});
    REQUIRE(same.ok());
    CHECK_EQ(same.value().port, 5);
#endif
}

#if DICXX_REFLECTION
TEST(the_alias_comes_before_the_annotations) {
    auto f = constructor<app::Annotated>();
    // the constructor of the alias and not the annotated one; the name of the alias and not that
    // of the parameter; and the name of the parameter where the alias gives none
    CHECK_EQ(f.provider().to_string(), "app::Annotated(app::Config, int@retries, app::Logger@audit) -> app::Annotated");
    app::Config config{1};
    int retries = 2;
    app::Logger log{3};
    Called run(f, {&config, &retries, &log});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 6);
}
#else
TEST(without_reflection_the_alias_names_a_call_and_not_a_declaration) {
    auto f = constructor<app::ShorterThanDeclared>();
    CHECK_EQ(f.provider().to_string(), "app::ShorterThanDeclared(app::Config) -> app::ShorterThanDeclared");
    app::Config config{5};
    Called run(f, {&config});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().sum, 8);
}
#endif
