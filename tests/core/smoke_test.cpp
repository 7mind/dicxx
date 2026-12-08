// One application through every phase: definition, verification during constant evaluation,
// planning, provisioning with a set, a modification, a resource and a subcontext, and the end of
// the components in reverse order, also after a failure.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <stdexcept>
#include <string>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;

// what happened, in order
std::vector<std::string> events;

struct Tracer {
    std::string name;
    explicit Tracer(std::string n) : name(std::move(n)) { events.push_back("+" + name); }
    Tracer(const Tracer&) = delete;
    Tracer& operator=(const Tracer&) = delete;
    ~Tracer() { events.push_back("-" + name); }
};

struct Config {
    int port = 80;
};
struct Logger {
    std::string prefix = "log";
    Tracer tracer{"Logger"};
};
struct Check {
    virtual ~Check() = default;
    virtual std::string name() const = 0;
};
struct DatabaseCheck : Check {
    Tracer tracer{"DatabaseCheck"};
    std::string name() const override { return "database"; }
};
struct DiskCheck : Check {
    explicit DiskCheck(const Config& config) : port(config.port) {}
    int port;
    Tracer tracer{"DiskCheck"};
    std::string name() const override { return "disk"; }
};
struct Monitor {
    Monitor(const Set<Check>& checks, Logger& log) {
        for (const Check& check : checks) {
            names += check.name() + " ";
        }
        names += log.prefix;
    }
    std::string names;
    Tracer tracer{"Monitor"};
};
struct Handle {
    int descriptor;
};
struct Request {
    std::string path;
};
struct Handler {
    Handler(const Request& request, Logger& log, Monitor& monitor) : text(log.prefix + " " + request.path + " | " + monitor.names) {}
    std::string text;
    Tracer tracer{"Handler"};
};
struct Server {
    explicit Server(Subcontext<Handler>& handlers) : handlers(&handlers) {}
    Subcontext<Handler>* handlers;
};
struct Bomb {
    explicit Bomb(Monitor&) { throw std::runtime_error("boom"); }
};

enum class Mode { test, prod };

constexpr Module requests() { return module(make<Handler>()); }

constexpr Module app() {
    return module(
        make<Config>().from_value(Config{8080}),
        make<Logger>().from([] { return Logger{}; }),
        modify<Logger>().by([](Logger& log, const Config& config) { log.prefix += ":" + std::to_string(config.port); }),
        many<Check>().add<DatabaseCheck>().add<DiskCheck>().tagged(Mode::prod),
        make<Monitor>(),
        make<Handle>().from_resource(
            [](Logger& log) {
                events.push_back("open " + log.prefix);
                return Handle{3};
            },
            [](Handle& handle) { events.push_back("close " + std::to_string(handle.descriptor)); }),
        make_subcontext<Handler>(requests()).local<Request>(),
        make<Server>(),
        make<Bomb>());
}

// every activation gives a plan for the server, the handle and the monitor; the bomb is not needed
#if DICXX_DEFINE_STATIC
constexpr StaticReport wiring = verify_static(app, Verification().roots<Server, Handle, Monitor>().allow_unused());
static_assert(wiring.ok, wiring.message);
#else
// verify_static keeps its report in static storage, which the frontend without static reflection
// cannot: the verification runs during constant evaluation all the same
static_assert(verify(app(), Verification().roots<Server, Handle, Monitor>().allow_unused()).ok());
#endif

// without the configuration the production assembly cannot be planned, and the report says why
constexpr Module without_config() { return module(many<Check>().add<DiskCheck>().tagged(Mode::prod), make<Monitor>(), make<Logger>().from([] { return Logger{}; })); }
#if DICXX_DEFINE_STATIC
constexpr StaticReport broken = verify_static(without_config, Verification().roots<Monitor>());
static_assert(!broken.ok);
#else
static_assert(!verify(without_config(), Verification().roots<Monitor>()).ok());
#endif

std::string joined(const std::vector<std::string>& parts) {
    std::string out;
    for (const std::string& part : parts) {
        out += part + " ";
    }
    return out;
}

}  // namespace

TEST(the_report_of_a_broken_module_names_the_missing_component) {
#if DICXX_DEFINE_STATIC
    const std::string message(broken.message);
#else
    const std::string message = verify(without_config(), Verification().roots<Monitor>()).to_string();
#endif
    CHECK(message.find("verification failed: 1 failure, 0 unused bindings") != std::string::npos);
    CHECK(message.find("missing binding: (anonymous namespace)::Config") != std::string::npos ||
          message.find("missing binding: {anonymous}::Config") != std::string::npos);
    CHECK(message.find("under: Mode:prod") != std::string::npos);
    CHECK(message.find("counterexample: Mode:prod") != std::string::npos);
    // the same answer at run time
    CHECK_EQ(verify(without_config(), Verification().roots<Monitor>()).to_string(), message);
}

TEST(an_application_is_planned_produced_used_and_ended) {
    events.clear();
    Injector injector;
    auto plan = injector.plan(app(), Activation{Mode::prod}, roots<Server, Handle>());
    REQUIRE(plan.has_value());
    {
        auto locator = injector.produce(*plan);
        REQUIRE(locator.has_value());
        CHECK_EQ(locator->get<Monitor>().names, "database disk log:8080");
        CHECK_EQ(locator->get<Handle>().descriptor, 3);
        CHECK(locator->find<Bomb>() == nullptr);

        Request request{"/orders"};
        auto served = locator->get<Server>().handlers->run([](Handler& handler) { return handler.text; }, local(request));
        REQUIRE(served.has_value());
        CHECK_EQ(*served, "log:8080 /orders | database disk log:8080");

        auto refused = locator->get<Server>().handlers->run([](Handler& handler) { return handler.text; });
        REQUIRE(!refused.has_value());
        CHECK(refused.error().to_string().ends_with("the local dependency (anonymous namespace)::Request is not given") ||
              refused.error().to_string().ends_with("the local dependency {anonymous}::Request is not given"));
    }
    // the handler of the run ended with the run; everything else in the reverse order of
    // construction, the handle through its release function
    CHECK_EQ(joined(events), "+Logger +DatabaseCheck +DiskCheck +Monitor open log:8080 +Handler -Handler close 3 -Monitor -DiskCheck "
                             "-DatabaseCheck -Logger ");
}

TEST(a_constructor_that_throws_ends_what_was_made) {
    events.clear();
    Injector injector;
    auto ran = injector.run(app(), Activation{Mode::test}, [](Bomb&, Handle&) {});
    REQUIRE(!ran.has_value());
    const ProvisioningError* error = std::get_if<ProvisioningError>(&ran.error().cause);
    REQUIRE(error != nullptr);
    CHECK(error->key == key_of<Bomb>());
    CHECK_EQ(error->cause.message, "boom");
    CHECK(error->cleanup.empty());
    // the disk check is not part of the test assembly
    CHECK_EQ(joined(events), "+Logger +DatabaseCheck +Monitor open log:8080 close 3 -Monitor -DatabaseCheck -Logger ");
}
