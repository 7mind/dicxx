// An application as a user of the frontend without static reflection writes it: no constructor is
// looked for, and every class says how it is constructed, or its binding says it. From the
// definition to the running components, with every form that says it: the member alias
// dicxx_inject without and with a NamedParameter, an aggregate, constructor_with, a function, a
// closure, a value, a factory and a subcontext, and with verify_static and plan_static over the
// module.
//
// This program is always compiled with DICXX_NO_REFLECTION and never with
// DICXX_CONSTRUCTOR_DETECTION, also by a compiler that has static reflection: what a user has by
// default is tested under every preset. The rest of the suite is built with the macro
// (cmake/DicxxTesting.cmake); no_reflection_test.cpp is the application whose constructors are
// looked for.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/dicxx.hpp"

#if DICXX_REFLECTION
#error "this test is about the frontend without static reflection: compile it with DICXX_NO_REFLECTION"
#endif
#if defined(DICXX_CONSTRUCTOR_DETECTION)
#error "this test is about what a user has by default: compile it without DICXX_CONSTRUCTOR_DETECTION"
#endif

namespace shop {

enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }

// Aggregates: they say nothing, and need not. These two are bound with values.
struct Config {
    std::string url = "db.internal";
    int port = 5432;
};
struct Logger {
    std::string prefix = "log";
};

struct Repository {
    virtual ~Repository() = default;
    virtual std::string describe() const = 0;
};
// The alias is a function type with the parameter types of the constructor that receives
// components.
struct Postgres : Repository {
    using dicxx_inject = void(const Config&, Logger&);

    Postgres(const Config& config, Logger& log) : text(log.prefix + " postgres at " + config.url) {}
    std::string describe() const override { return text; }
    std::string text;
};
// A class that takes nothing says that: it has a virtual function, so it is no aggregate, and the
// constructor that the compiler gives it is not looked for either.
struct InMemory : Repository {
    using dicxx_inject = void();

    std::string describe() const override { return "memory"; }
};

// A NamedParameter stands for a parameter that receives the component of a name. The class has a
// second constructor, which the alias leaves aside.
struct Mailer {
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<const std::string&, "sender">);

    Mailer(Logger& log, const std::string& sender) : text(log.prefix + " mail from " + sender) {}
    explicit Mailer(std::string text) : text(std::move(text)) {}

    std::string text;
};

// An alias without a NamedParameter needs no header of the library. Where such a class takes a
// component that has a name, the binding names the parameter.
struct Greeting {
    using dicxx_inject = void(const std::string&);

    explicit Greeting(const std::string& sender) : text("greetings from " + sender) {}
    std::string text;
};

// An aggregate that is made from components: one per data member, in their order, and no alias.
struct Endpoint {
    const Config& config;
    Logger* log;
};
// An aggregate whose alias names one of its components.
struct Limits {
    using dicxx_inject = void(dicxx::NamedParameter<int, "retries">, const Config&);

    int retries;
    const Config& config;
};

// Three classes that say nothing about their constructors, as the classes of a library that the
// application cannot change. They are no components by their type alone: the binding of each says
// how it is made. Cache is bound by the parameter types of the call, constructor_with.
struct Cache {
    explicit Cache(Repository& repository, int size = 16) : text(repository.describe() + " cached " + std::to_string(size)) {}
    std::string text;
};
// Clock is bound with a function.
struct Clock {
    explicit Clock(int offset) : offset(offset) {}
    int offset;
};
inline Clock make_clock(const Config& config) { return Clock(config.port % 100); }
// Notifier is bound with a closure.
struct Notifier {
    Notifier(std::string target, Mailer& mailer) : text(mailer.text + " to " + target) {}
    std::string text;
};

// The elements of a set: one class that declares its constructor, and one that is added by the
// parameter types of the call.
struct Check {
    virtual ~Check() = default;
    virtual std::string name() const = 0;
};
struct RepositoryCheck : Check {
    using dicxx_inject = void(Repository&);

    explicit RepositoryCheck(Repository& repository) : repository(&repository) {}
    std::string name() const override { return "check of " + repository->describe(); }
    Repository* repository;
};
struct ClockCheck : Check {
    explicit ClockCheck(const Clock& clock) : offset(clock.offset) {}
    std::string name() const override { return "check of the clock at " + std::to_string(offset); }
    int offset;
};

// What a factory makes. The alias of Letter has the parameter that the caller supplies and the one
// that is a component; Invoice is made by a function.
struct Letter {
    using dicxx_inject = void(std::string, Mailer&);

    Letter(std::string recipient, Mailer& mailer) : text(mailer.text + " for " + recipient) {}
    std::string text;
};
struct Invoice {
    std::string customer;
    int amount;
    std::string from;
};
inline Invoice make_invoice(Repository& repository, std::string customer, int amount) {
    return Invoice{std::move(customer), amount, repository.describe()};
}

// What lives for one request: the request comes from the caller of the subcontext.
struct Request {
    std::string path;
};
struct Handler {
    using dicxx_inject = void(const Request&, Repository&, const Logger&);

    Handler(const Request& request, Repository& repository, const Logger& log)
        : answer(log.prefix + ": " + request.path + " from " + repository.describe()) {}
    std::string answer;
};

struct Service {
    using dicxx_inject = void(Repository&, Cache&, const Endpoint&, const dicxx::Set<Check>&, Notifier&,
                              dicxx::Subcontext<Handler>&, std::function<Letter(std::string)>,
                              std::function<Invoice(std::string, int)>, Limits);

    Service(Repository& repository, Cache& cache, const Endpoint& endpoint, const dicxx::Set<Check>& checks, Notifier& notifier,
            dicxx::Subcontext<Handler>& handlers, std::function<Letter(std::string)> letters,
            std::function<Invoice(std::string, int)> invoices, Limits limits)
        : repository(&repository),
          cache(&cache),
          endpoint(&endpoint),
          notifier(&notifier),
          handlers(&handlers),
          letters(std::move(letters)),
          invoices(std::move(invoices)),
          retries(limits.retries) {
        for (const Check& check : checks) {
            names.push_back(check.name());
        }
    }
    Repository* repository;
    Cache* cache;
    const Endpoint* endpoint;
    Notifier* notifier;
    dicxx::Subcontext<Handler>* handlers;
    std::function<Letter(std::string)> letters;
    std::function<Invoice(std::string, int)> invoices;
    int retries;
    std::vector<std::string> names;
};

inline std::string sender_of(const Config& config, const Logger& log) { return log.prefix + "@" + config.url; }

constexpr dicxx::Module requests() {
    using namespace dicxx;
    return module(make<Handler>());
}

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        // values
        make<Config>().from_value(Config{}),
        make<Logger>().from_value(Logger{}),
        make<int>().named("retries").from_value(3),
        // classes that declare their constructor, and aggregates
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        make<Mailer>(),
        make<Endpoint>(),
        make<Limits>(),
        // a function
        make<std::string>().named("sender").from<&sender_of>(),
        // classes that declare nothing: the parameter types of the call, a function, a closure
        make<Cache>().from(constructor_with<Cache, Repository&>()),
        make<Clock>().from<&make_clock>(),
        make<Notifier>().from([](Mailer& mailer) { return Notifier("ops", mailer); }),
        // a set
        many<Check>().add<RepositoryCheck>().add(constructor_with<ClockCheck, const Clock&>()),
        // a subcontext
        make_subcontext<Handler>(requests()).local<Request>(),
        // factories: of a class that declares its constructor, and of a function
        make<std::function<Letter(std::string)>>().from(factory_of<Letter(std::string), Letter>()),
        make<std::function<Invoice(std::string, int)>>().from(factory<Invoice(std::string, int)>(&make_invoice)),
        make<Service>());
}

// both assemblies are verified by the compiler, and one is planned by it
constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);

constexpr dicxx::StaticPlan production = dicxx::plan_static(app, dicxx::Activation{Repo::prod}, dicxx::roots<Service>());
static_assert(production.ok(), production.message());

}  // namespace shop

namespace {

using namespace dicxx;
using namespace shop;
using dicxx::detail::constructible_from_components;
using dicxx::detail::Construction;
using dicxx::detail::construction_of;

// What a class declares decides, and an aggregate is read without a declaration.
static_assert(construction_of<Postgres> == Construction::declared);
static_assert(construction_of<InMemory> == Construction::declared);
static_assert(construction_of<Mailer> == Construction::declared);
static_assert(construction_of<Greeting> == Construction::declared);
static_assert(construction_of<Limits> == Construction::declared);
static_assert(construction_of<RepositoryCheck> == Construction::declared);
static_assert(construction_of<Letter> == Construction::declared);
static_assert(construction_of<Handler> == Construction::declared);
static_assert(construction_of<Service> == Construction::declared);
static_assert(construction_of<Config> == Construction::aggregate);
static_assert(construction_of<Endpoint> == Construction::aggregate);
// No constructor is looked for. A class that declares nothing is no component by its type alone,
// whether it has one constructor or one with a default argument: make<Cache>() without an
// implementation does not compile, and the message names the ways out (the test
// functoid.readers.misuse.constructor_not_declared has its words).
static_assert(construction_of<Cache> == Construction::constructor_not_declared);
static_assert(construction_of<Clock> == Construction::constructor_not_declared);
static_assert(construction_of<Notifier> == Construction::constructor_not_declared);
static_assert(construction_of<ClockCheck> == Construction::constructor_not_declared);
static_assert(!constructible_from_components<Cache>());
static_assert(!constructible_from_components<Clock>());
static_assert(!constructible_from_components<Notifier>());
static_assert(!constructible_from_components<ClockCheck>());

// has reports whether a text has a line, and prints the text when it has not.
bool has(const std::string& text, std::string_view line) {
    const bool found = text.find(line) != std::string::npos;
    if (!found) {
        std::fprintf(stderr, "    missing: %.*s\n%s\n", static_cast<int>(line.size()), line.data(), text.c_str());
    }
    return found;
}

void check_production(const Service& service) {
    CHECK_EQ(service.repository->describe(), "log postgres at db.internal");
    CHECK_EQ(service.cache->text, "log postgres at db.internal cached 16");
    CHECK_EQ(service.endpoint->config.port, 5432);
    CHECK_EQ(service.endpoint->log->prefix, "log");
    CHECK_EQ(service.notifier->text, "log mail from log@db.internal to ops");
    CHECK_EQ(service.retries, 3);
    CHECK(service.names == std::vector<std::string>({"check of log postgres at db.internal", "check of the clock at 32"}));
}

}  // namespace

TEST(the_plan_names_what_the_classes_and_the_bindings_say) {
    const auto planned = plan(app(), Activation{Repo::prod}, roots<Service>());
    REQUIRE(planned.has_value());
    const std::string text = planned->to_string();
    CHECK(has(text, "under the activation repo:prod"));
    // what the classes declare with the alias, with the name that one of them gives
    CHECK(has(text, "shop::Repository := shop::Postgres(shop::Config, shop::Logger) -> shop::Postgres {repo:prod}"));
    CHECK(has(text, "shop::Mailer := shop::Mailer(shop::Logger, std::string@sender) -> shop::Mailer"));
    // the aggregates, without an alias and with one
    CHECK(has(text, "shop::Endpoint := shop::Endpoint(shop::Config, shop::Logger) -> shop::Endpoint"));
    CHECK(has(text, "shop::Limits := shop::Limits(int@retries, shop::Config) -> shop::Limits"));
    // a function
    CHECK(has(text, "std::string@sender := shop::sender_of(shop::Config, shop::Logger) -> std::string"));
    // the classes that declare nothing, as their bindings say: a call that is named, a function
    CHECK(has(text, "shop::Cache := shop::Cache(shop::Repository) -> shop::Cache"));
    CHECK(has(text, "shop::Clock := shop::make_clock(shop::Config) -> shop::Clock"));
    CHECK(has(text, "+ shop::RepositoryCheck(shop::Repository) -> shop::RepositoryCheck"));
    CHECK(has(text, "+ shop::ClockCheck(shop::Clock) -> shop::ClockCheck"));
    // the factories: the recipient, the customer and the amount come from the caller, and what is
    // left of the parameters is a component
    CHECK(has(text, "factory of shop::Letter(shop::Mailer) -> std::function<shop::Letter(std::string)>"));
    CHECK(has(text, "(shop::Repository) -> std::function<shop::Invoice(std::string, int)>"));
    CHECK(has(text, "shop::Service := shop::Service(shop::Repository, shop::Cache, shop::Endpoint, dicxx::Set<shop::Check>, "
                    "shop::Notifier, dicxx::Subcontext<shop::Handler>, std::function<shop::Letter(std::string)>, "
                    "std::function<shop::Invoice(std::string, int)>, shop::Limits) -> shop::Service"));
    // under the other choice the class that takes nothing
    const auto in_memory = plan(app(), Activation{Repo::dummy}, roots<Repository>());
    REQUIRE(in_memory.has_value());
    CHECK(has(in_memory->to_string(), "shop::Repository := shop::InMemory() -> shop::InMemory {repo:dummy}"));
}

TEST(the_application_runs_under_both_choices) {
    Injector injector;
    {
        const auto planned = injector.plan(app(), Activation{Repo::prod}, roots<Service>());
        REQUIRE(planned.has_value());
        const auto locator = injector.produce(*planned);
        if (!locator.has_value()) {
            std::fprintf(stderr, "%s\n", locator.error().to_string().c_str());
        }
        REQUIRE(locator.has_value());
        check_production(locator->get<Service>());
        // the aggregate holds the components themselves
        CHECK(&locator->get<Endpoint>().config == &locator->get<Config>());
        CHECK(locator->get<Endpoint>().log == &locator->get<Logger>());
    }
    {
        auto ran = injector.run(app(), Activation{Repo::dummy}, [](Service& service) { return service.cache->text; });
        REQUIRE(ran.has_value());
        CHECK_EQ(*ran, "memory cached 16");
    }
}

TEST(a_subcontext_and_two_factories) {
    const auto planned = plan(app(), Activation{Repo::dummy}, roots<Service>());
    REQUIRE(planned.has_value());
    const auto locator = Injector().produce(*planned);
    REQUIRE(locator.has_value());
    const Service& service = locator->get<Service>();
    // a request: the Handler is made by the constructor that it declares, and lives for the call
    Request request{"/orders"};
    auto answer = service.handlers->run([](Handler& handler) { return handler.answer; }, local(request));
    REQUIRE(answer.has_value());
    CHECK_EQ(*answer, "log: /orders from memory");
    // assisted injection, by the declared constructor of a class and by a function
    CHECK_EQ(service.letters("alice").text, "log mail from log@db.internal for alice");
    const Invoice invoice = service.invoices("bob", 7);
    CHECK_EQ(invoice.customer + ":" + std::to_string(invoice.amount) + ":" + invoice.from, "bob:7:memory");
}

TEST(a_function_is_run_with_named_components) {
    auto ran = Injector().run(app(), Activation{Repo::dummy},
                              functoid([](const std::string& sender, const Clock& clock, int retries) {
                                  return sender + " at " + std::to_string(clock.offset) + " *" + std::to_string(retries);
                              })
                                  .annotate_arg(0, "sender")
                                  .annotate_arg(2, "retries"));
    if (!ran.has_value()) {
        std::fprintf(stderr, "%s\n", ran.error().to_string().c_str());
    }
    REQUIRE(ran.has_value());
    CHECK_EQ(*ran, "log@db.internal at 32 *3");
}

TEST(a_binding_names_the_parameter_of_a_class_whose_alias_names_none) {
    const Module greetings =
        module(make<std::string>().named("sender").from_value(std::string("ops")), make<Greeting>().annotate_arg(0, "sender"));
    const auto planned = plan(greetings, Activation{}, roots<Greeting>());
    REQUIRE(planned.has_value());
    CHECK(has(planned->to_string(), "shop::Greeting := shop::Greeting(std::string@sender) -> shop::Greeting"));
    const auto text = Injector().run(greetings, Activation{}, [](Greeting& greeting) { return greeting.text; });
    REQUIRE(text.has_value());
    CHECK_EQ(*text, "greetings from ops");
}

TEST(the_compiler_verifies_and_plans_the_application) {
    CHECK(wiring.ok);
    CHECK_EQ(std::string(wiring.message), verify(app(), Verification().roots<Service>()).to_string());
    CHECK(std::string_view(wiring.message).starts_with("verification passed"));
    // the plan of the compiler is the plan of the program, and makes the same components
    const auto thawed = production.thaw(app());
    REQUIRE(thawed.has_value());
    const auto planned = plan(app(), Activation{Repo::prod}, roots<Service>());
    REQUIRE(planned.has_value());
    CHECK_EQ(thawed->to_string(), planned->to_string());
    const auto locator = Injector().produce(*thawed);
    REQUIRE(locator.has_value());
    check_production(locator->get<Service>());
}

TEST(a_missing_component_is_found_by_the_verification) {
    // without the sender the Mailer cannot be made: the report names the component as the alias
    // of the class names it
    const Module without = module(make<Logger>().from_value(Logger{}), make<Mailer>());
    const Report report = verify(without, Verification().roots<Mailer>());
    CHECK(!report.ok());
    const std::string text = report.to_string();
    CHECK(has(text, "missing binding: std::string@sender"));
    CHECK(has(text, "shop::Mailer(shop::Logger, std::string@sender) -> shop::Mailer"));
}
