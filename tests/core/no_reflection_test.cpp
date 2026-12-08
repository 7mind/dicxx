// An application that is written for the frontend without static reflection, from its definition
// to the running components: classes whose constructor is found, classes that declare it with
// dicxx_inject, an axis with an AxisDeclaration, named components, a set, a factory and a
// function that is run with components.
//
// This program is always compiled with DICXX_NO_REFLECTION, also by a compiler that has static
// reflection: the frontend is the same code for every compiler, and is tested under every preset.
// It is built with DICXX_CONSTRUCTOR_DETECTION, as the suite is (cmake/DicxxTesting.cmake): a
// constructor is found only where that macro asks the library to look for it. The application
// that a user writes without the macro is without_detection_test.cpp.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <functional>
#include <string>
#include <variant>
#include <vector>

#include "dicxx/dicxx.hpp"

#if DICXX_REFLECTION
#error "this test is about the frontend without static reflection: compile it with DICXX_NO_REFLECTION"
#endif

namespace shop {

// the axis of the application: its name and the name of one choice are declared
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "memory"); }

struct Config {
    std::string url = "db.internal";
    int port = 5432;
};

struct Logger {
    std::string prefix = "log";
};

// an interface and two implementations whose one constructor is found
struct Repository {
    virtual ~Repository() = default;
    virtual std::string describe() const = 0;
};
struct Postgres : Repository {
    // by reference to a const object, and by value: the parameter that is read as "Logger&"
    Postgres(const Config& config, Logger log) : text(log.prefix + " postgres at " + config.url) {}
    std::string describe() const override { return text; }
    std::string text;
};
struct InMemory : Repository {
    std::string describe() const override { return "memory"; }
};

// a class with two constructors says which one receives components, and names one of them
struct Mailer {
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<const std::string&, "sender">);

    Mailer(Logger& log, const std::string& sender) : text(log.prefix + " mail from " + sender) {}
    explicit Mailer(std::string text) : text(std::move(text)) {}

    std::string text;
};

// an aggregate: one component per data member, and a name for one of them
struct Limits {
    using dicxx_inject = void(dicxx::NamedParameter<int, "retries">, const Config&);

    int retries;
    const Config& config;
};

// a class whose constructor is not found, because it has a default argument: it is bound by the
// parameter types of the call
struct Cache {
    explicit Cache(Repository& repository, int size = 16) : text(repository.describe() + " cached " + std::to_string(size)) {}
    std::string text;
};

// a class that takes a std::variant by value: its constructor is found like any other, although
// the variant has a constructor template that asks what its argument converts to
struct Notifier {
    using Target = std::variant<int, std::string>;

    Notifier(Target target, Mailer& mailer) : text(mailer.text + " to " + std::get<std::string>(target)) {}
    std::string text;
};

// the elements of a set
struct Check {
    virtual ~Check() = default;
    virtual std::string name() const = 0;
};
struct RepositoryCheck : Check {
    explicit RepositoryCheck(Repository& repository) : repository(&repository) {}
    std::string name() const override { return "check of " + repository->describe(); }
    Repository* repository;
};
struct ConfigCheck : Check {
    explicit ConfigCheck(const Config* config) : port(config->port) {}
    std::string name() const override { return "check of port " + std::to_string(port); }
    int port;
};

// what a factory makes: the recipient comes from the caller, the mailer is a component
struct Letter {
    Letter(std::string recipient, Mailer& mailer) : text(mailer.text + " for " + recipient) {}
    std::string text;
};

struct Service {
    Service(Repository& repository, Cache& cache, const dicxx::Set<Check>& checks, Notifier& notifier,
            std::function<Letter(std::string)> letters, Limits limits)
        : repository(&repository), cache(&cache), notifier(&notifier), letters(std::move(letters)), retries(limits.retries) {
        for (const Check& check : checks) {
            names.push_back(check.name());
        }
    }
    Repository* repository;
    Cache* cache;
    Notifier* notifier;
    std::function<Letter(std::string)> letters;
    int retries;
    std::vector<std::string> names;
};

inline std::string sender_of(const Config& config, const Logger& log) { return log.prefix + "@" + config.url; }

// A component whose type is a pointer, the handle of a C library, and a class that takes it by
// reference to const: the class depends on the handle, and not on a Connection that happens to
// be a component too.
struct Connection {
    int descriptor = 0;
};
using Handle = Connection*;
struct Session {
    explicit Session(Handle const& handle) : descriptor(handle->descriptor) {}
    int descriptor;
};
inline Connection opened{42};

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        make<Config>().from_value(Config{}),
        make<Logger>().from_value(Logger{}),
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        // the parameters of a function have no names: the binding names what it makes
        make<std::string>().named("sender").from<&sender_of>(),
        make<std::string>().named("recipient").from_value(std::string("ops")),
        make<Mailer>(),
        make<int>().named("retries").from_value(3),
        make<Limits>(),
        make<Cache>().from(constructor_with<Cache, Repository&>()),
        // a closure names its parameter with annotate_arg
        make<Notifier::Target>().from(functoid([](const std::string& recipient) { return Notifier::Target(recipient); })
                                          .annotate_arg(0, "recipient")),
        make<Notifier>(),
        many<Check>().add<RepositoryCheck>().add<ConfigCheck>(),
        make<std::function<Letter(std::string)>>().from(factory_of<Letter(std::string), Letter>()),
        make<Service>());
}

}  // namespace shop

namespace {

using namespace dicxx;
using namespace shop;

// The application is verified during constant evaluation, under both choices of its axis.
static_assert(verify(app(), Verification().roots<Service>()).ok());
// a hole is found there too: nothing makes the Repository when the axis is left without one
static_assert(!verify(module(make<Repository>().tagged(Repo::prod).from<InMemory>(), make<Cache>().from(constructor_with<Cache, Repository&>())),
                      Verification().roots<Cache>())
                   .ok());

}  // namespace

TEST(a_handle_that_is_taken_by_reference_is_the_component_that_is_the_pointer) {
    // found by review: the Session was made from the other Connection
    const Module sessions =
        module(make<Handle>().from_value(&opened), make<Connection>().from_value(Connection{7}), make<Session>());
    const auto planned = plan(sessions, Activation{}, roots<Session>());
    REQUIRE(planned.has_value());
    CHECK(planned->to_string().find("make shop::Session := shop::Session(shop::Connection*) -> shop::Session") != std::string::npos);
    const auto descriptor = Injector().run(sessions, Activation{}, [](Session& session) { return session.descriptor; });
    REQUIRE(descriptor.has_value());
    CHECK_EQ(*descriptor, 42);
}

TEST(the_plan_names_what_the_readers_found) {
    const auto planned = plan(app(), Activation{Repo::prod}, roots<Service>());
    REQUIRE(planned.has_value());
    const std::string text = planned->to_string();
    auto has = [&](std::string_view line) {
        const bool found = text.find(line) != std::string::npos;
        if (!found) {
            std::fprintf(stderr, "    missing in the plan: %.*s\n%s\n", static_cast<int>(line.size()), line.data(), text.c_str());
        }
        return found;
    };
    CHECK(has("under the activation repo:prod"));
    // the constructor that was found, with the parameter that it takes by value
    CHECK(has("shop::Repository := shop::Postgres(shop::Config, shop::Logger) -> shop::Postgres {repo:prod}"));
    // the function, whose parameters have the types of its pointer
    CHECK(has("std::string@sender := shop::sender_of(shop::Config, shop::Logger) -> std::string"));
    // what the classes declare
    CHECK(has("shop::Mailer := shop::Mailer(shop::Logger, std::string@sender) -> shop::Mailer"));
    CHECK(has("shop::Limits := shop::Limits(int@retries, shop::Config) -> shop::Limits"));
#if defined(__clang__)
    CHECK(has("shop::Notifier := shop::Notifier(std::variant<int, std::string>, shop::Mailer) -> shop::Notifier"));
#else
    // GCC writes a string that is one of several arguments of a template in full, with reflection
    // as without
    CHECK(has("shop::Notifier := shop::Notifier(std::variant<int, std::basic_string<char, std::char_traits<char>, "
              "std::allocator<char>>>, shop::Mailer) -> shop::Notifier"));
#endif
    // the call that was named
    CHECK(has("shop::Cache := shop::Cache(shop::Repository) -> shop::Cache"));
    CHECK(has("+ shop::RepositoryCheck(shop::Repository) -> shop::RepositoryCheck"));
    CHECK(has("+ shop::ConfigCheck(shop::Config) -> shop::ConfigCheck"));
    // the factory: the Mailer is the component, the recipient comes from the caller
    CHECK(has("factory of shop::Letter(shop::Mailer) -> std::function<shop::Letter(std::string)>"));
    CHECK(has("shop::Service := shop::Service(shop::Repository, shop::Cache, dicxx::Set<shop::Check>, shop::Notifier, "
              "std::function<shop::Letter(std::string)>, shop::Limits) -> shop::Service"));
}

TEST(the_application_runs_under_both_choices) {
    Injector injector;
    {
        const auto planned = plan(app(), Activation{Repo::prod}, roots<Service>());
        REQUIRE(planned.has_value());
        const auto locator = injector.produce(*planned);
        if (!locator.has_value()) {
            std::fprintf(stderr, "%s\n", locator.error().to_string().c_str());
        }
        REQUIRE(locator.has_value());
        const Service& service = locator->get<Service>();
        CHECK_EQ(service.repository->describe(), "log postgres at db.internal");
        CHECK_EQ(service.cache->text, "log postgres at db.internal cached 16");
        CHECK_EQ(service.notifier->text, "log mail from log@db.internal to ops");
        CHECK_EQ(service.retries, 3);
        CHECK(service.names == std::vector<std::string>({"check of log postgres at db.internal", "check of port 5432"}));
        CHECK_EQ(service.letters("alice").text, "log mail from log@db.internal for alice");
        // the logger that Postgres took by value was copied: the component is as it was
        CHECK_EQ(locator->get<Logger>().prefix, "log");
    }
    {
        // the choice by the name that the declaration gave it
        const auto activation = parse_activation<Repo>("repo:memory");
        REQUIRE(activation.has_value());
        auto ran = injector.run(app(), *activation, [](Service& service) { return service.cache->text; });
        REQUIRE(ran.has_value());
        CHECK_EQ(*ran, "memory cached 16");
    }
}

TEST(a_function_is_run_with_named_components) {
    // the parameters of the closure cannot be named where they are declared
    auto ran = Injector().run(app(), Activation{Repo::dummy},
                              functoid([](const std::string& sender, const std::string& recipient, int retries) {
                                  return sender + ">" + recipient + "*" + std::to_string(retries);
                              })
                                  .annotate_arg(0, "sender")
                                  .annotate_arg(1, "recipient")
                                  .annotate_arg(2, "retries"));
    if (!ran.has_value()) {
        std::fprintf(stderr, "%s\n", ran.error().to_string().c_str());
    }
    REQUIRE(ran.has_value());
    CHECK_EQ(*ran, "log@db.internal>ops*3");
}

TEST(a_missing_component_is_reported_with_the_names_that_were_declared) {
    // without the sender the Mailer cannot be made, and the report names the component as the
    // class declares it
    const Module without = module(make<Logger>().from_value(Logger{}), make<Mailer>());
    const Report report = verify(without, Verification().roots<Mailer>());
    CHECK(!report.ok());
    const std::string text = report.to_string();
    CHECK(text.find("missing binding: std::string@sender") != std::string::npos);
    CHECK(text.find("shop::Mailer(shop::Logger, std::string@sender) -> shop::Mailer") != std::string::npos);
}
