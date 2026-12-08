// A plan made during constant evaluation is static data of the program; joined with the module at
// run time it is the plan that planning then would give.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;

struct Config {
    int port = 80;
};
struct Logger {
    std::string prefix = "log";
};
struct Check {
    virtual ~Check() = default;
    virtual std::string name() const = 0;
};
struct DatabaseCheck : Check {
    std::string name() const override { return "database"; }
};
struct DiskCheck : Check {
    explicit DiskCheck(const Config& config) : port(config.port) {}
    int port;
    std::string name() const override { return "disk"; }
};
// Monitor names one of its components: by an annotation, and without static reflection by the
// member alias dicxx_inject.
struct Monitor {
#if DICXX_REFLECTION
    Monitor(const Set<Check>& checks, Logger& log, [[=dicxx::named("region")]] const std::string& region) {
#else
    using dicxx_inject = void(const Set<Check>&, Logger&, dicxx::NamedParameter<const std::string&, "region">);
    Monitor(const Set<Check>& checks, Logger& log, const std::string& region) {
#endif
        for (const Check& check : checks) {
            names += check.name() + " ";
        }
        names += log.prefix + " " + region;
    }
    std::string names;
};
struct Request {
    std::string path;
};
struct Handler {
    Handler(const Request& request, Monitor& monitor) : text(request.path + " | " + monitor.names) {}
    std::string text;
};
struct Server {
    explicit Server(Subcontext<Handler>& handlers) : handlers(&handlers) {}
    Subcontext<Handler>* handlers;
};

enum class Mode { test, prod };

constexpr Module requests() { return module(make<Handler>()); }

constexpr Module app() {
    return module(make<Config>().from_value(Config{8080}), make<Logger>().from([] { return Logger{}; }),
                  modify<Logger>().by([](Logger& log, const Config& config) { log.prefix += ":" + std::to_string(config.port); }),
                  make<std::string>().named("region").from_value("eu"),
                  many<Check>().add<DatabaseCheck>().add<DiskCheck>().tagged(Mode::prod), make<Monitor>(),
                  make_subcontext<Handler>(requests()).local<Request>(), make<Server>());
}

// a module of the same number of bindings and other keys
constexpr Module lookalike() {
    return module(make<Config>().from_value(Config{1}), make<Logger>().from([] { return Logger{}; }),
                  make<int>().from_value(1), make<long>().from_value(2L), make<short>().from_value(short{3}),
                  make<char>().from_value('c'), make<bool>().from_value(true), make<double>().from_value(1.0),
                  make<float>().from_value(1.0F), make<unsigned>().from_value(1U), make<unsigned long>().from_value(1UL));
}

// One shape, several modules: the bindings are defined at the same place whatever the closure is.
template <class MakeLogger> constexpr Module with_logger(MakeLogger make_logger) {
    return module(make<Config>().from_value(Config{1}), make<Logger>().from(make_logger));
}
constexpr Module quiet() {
    return with_logger([] { return Logger{"quiet"}; });
}
constexpr Module loud() {
    return with_logger([] { return Logger{"loud"}; });
}
// the closure takes a component: the binding of the logger has another dependency
constexpr Module configured() {
    return with_logger([](const Config& config) { return Logger{std::to_string(config.port)}; });
}

constexpr StaticPlan quiet_plan = plan_static(quiet, {}, roots<Logger>());
static_assert(quiet_plan.ok(), quiet_plan.message());

constexpr StaticPlan production = plan_static(app, {Mode::prod}, roots<Server>());
static_assert(production.ok(), production.message());

constexpr StaticPlan for_tests = plan_static(app, {Mode::test}, roots<Server, Config>());
static_assert(for_tests.ok(), for_tests.message());

// the element of the set is conditional on an axis that this activation leaves open
constexpr StaticPlan undecided = plan_static(app, {}, roots<Server>());
static_assert(!undecided.ok());

// a module value works like the function that builds it
constexpr StaticPlan from_value = plan_static(app(), {Mode::prod}, roots<Monitor>());
static_assert(from_value.ok());

bool same_steps(const Plan& a, const Plan& b) {
    if (a.steps().size() != b.steps().size() || a.roots() != b.roots() || a.activation() != b.activation()) {
        return false;
    }
    for (std::size_t i = 0; i < a.steps().size(); ++i) {
        const Step& x = a.steps()[i];
        const Step& y = b.steps()[i];
        // bindings compare by identity: both plans must refer to the bindings of the one module
        if (x.key != y.key || x.kind != y.kind || x.binding != y.binding || x.modifications != y.modifications ||
            x.elements != y.elements || x.dependencies != y.dependencies || x.subplan.has_value() != y.subplan.has_value()) {
            return false;
        }
        if (x.subplan.has_value() && !same_steps(*x.subplan, *y.subplan)) {
            return false;
        }
    }
    return true;
}

}  // namespace

TEST(a_thawed_plan_is_the_plan_that_planning_gives) {
    const Module module = app();
    auto thawed = production.thaw(module);
    REQUIRE(thawed.has_value());
    auto planned = plan(module, Activation{Mode::prod}, roots<Server>());
    REQUIRE(planned.has_value());
    CHECK(same_steps(*thawed, *planned));
    CHECK_EQ(thawed->to_string(), planned->to_string());

    auto thawed_test = for_tests.thaw(module);
    REQUIRE(thawed_test.has_value());
    auto planned_test = plan(module, Activation{Mode::test}, roots<Server, Config>());
    REQUIRE(planned_test.has_value());
    CHECK(same_steps(*thawed_test, *planned_test));
    // the two assemblies differ: the disk check is in production only
    CHECK(thawed->to_string() != thawed_test->to_string());
}

// The compiler does not make the text of a plan it has made: rendering every step during constant
// evaluation was a third of what plan_static cost, and more the longer the name of the source
// file (static_plan_cost.cmake). The thawed plan is rendered when the program runs.
TEST(a_plan_that_was_made_has_no_message) {
    CHECK(production.message().empty());
    CHECK(for_tests.message().empty());
    CHECK(quiet_plan.message().empty());
    CHECK(!undecided.message().empty());
}

TEST(a_thawed_plan_is_produced_like_any_other) {
    auto thawed = production.thaw(app());
    REQUIRE(thawed.has_value());
    auto locator = Injector().produce(*thawed);
    REQUIRE(locator.has_value());
    CHECK_EQ(locator->get<Monitor>().names, "database disk log:8080 eu");
    Request request{"/orders"};
    auto served = locator->get<Server>().handlers->run([](Handler& handler) { return handler.text; }, local(request));
    REQUIRE(served.has_value());
    CHECK_EQ(*served, "/orders | database disk log:8080 eu");
}

TEST(a_plan_that_could_not_be_made_says_why_and_does_not_thaw) {
    const std::string message(undecided.message());
    CHECK(message.starts_with("planning failed under the activation (empty): 1 issue"));
    CHECK(message.find("condition on an unset axis") != std::string::npos);
    CHECK(message.find("axis without a choice: Mode") != std::string::npos);
    auto thawed = undecided.thaw(app());
    REQUIRE(!thawed.has_value());
    CHECK_EQ(thawed.error(), message);
}

TEST(a_plan_is_not_joined_with_another_module) {
    auto fewer = production.thaw(requests());
    REQUIRE(!fewer.has_value());
    CHECK(fewer.error().starts_with("the plan was made from a module of "));

    // as many bindings, other keys
    REQUIRE_EQ(lookalike().size(), app().size() + requests().size());
    auto other = production.thaw(lookalike());
    REQUIRE(!other.has_value());
    CHECK(other.error().starts_with("the plan was not made from this module: the bindings differ"));

    // the same keys at the same places, another dependency: the plan would lack the configuration
    auto wider = quiet_plan.thaw(configured());
    REQUIRE(!wider.has_value());
    CHECK(wider.error().starts_with("the plan was not made from this module: the bindings differ"));
}

TEST(a_plan_joins_any_module_of_the_same_shape) {
    // planning reads the shape of a module, not what its providers do: the plan of one module is
    // the plan of every module of that shape
    auto thawed = quiet_plan.thaw(loud());
    REQUIRE(thawed.has_value());
    auto planned = plan(loud(), Activation{}, roots<Logger>());
    REQUIRE(planned.has_value());
    CHECK_EQ(thawed->to_string(), planned->to_string());
    auto locator = Injector().produce(*thawed);
    REQUIRE(locator.has_value());
    CHECK_EQ(locator->get<Logger>().prefix, "loud");
}
