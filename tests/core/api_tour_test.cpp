// The code of docs/api.md, compiled and run: one small application that uses every part of the
// public interface that the document shows.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace tour {

// ---- an application, written without the library ----

struct Config {
    std::string dsn;
    int pool = 4;
};

struct Repository {
    virtual ~Repository() = default;
    virtual std::string describe() const = 0;
};
struct Postgres : Repository {
    explicit Postgres(const Config& config) : dsn(config.dsn) {}
    std::string describe() const override { return "postgres at " + dsn; }
    std::string dsn;
};
struct InMemory : Repository {
    std::string describe() const override { return "memory"; }
};

struct Logger {
    std::string prefix;
};

struct Check {
    virtual ~Check() = default;
    virtual std::string name() const = 0;
};
struct RepositoryCheck : Check {
    explicit RepositoryCheck(Repository& repository) : repository(&repository) {}
    std::string name() const override { return "repository"; }
    Repository* repository;
};
struct DiskCheck : Check {
    std::string name() const override { return "disk"; }
};

struct Request {
    std::string path;
};
struct Handler {
    Handler(const Request& request, Repository& repository, const Logger& logger)
        : answer(logger.prefix + request.path + " from " + repository.describe()) {}
    std::string answer;
};

struct Invoice {
    std::string customer;
    int amount;
    std::string from;
};
inline Invoice make_invoice(Repository& repository, std::string customer, int amount) {
    return Invoice{std::move(customer), amount, repository.describe()};
}

struct Service {
    Service(Repository& repository, const dicxx::Set<Check>& checks, dicxx::Subcontext<Handler>& handlers,
            std::function<Invoice(std::string, int)> invoices)
        : repository(&repository), checks(&checks), handlers(&handlers), invoices(std::move(invoices)) {}
    Repository* repository;
    const dicxx::Set<Check>* checks;
    dicxx::Subcontext<Handler>* handlers;
    std::function<Invoice(std::string, int)> invoices;
};

// ---- the wiring ----

// The axis has its name from an annotation; without static reflection, where an annotation cannot
// be written, from an AxisDeclaration.
#if DICXX_REFLECTION
enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
#else
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
#endif
enum class Mode { test, live };

constexpr dicxx::Module requests() {
    using namespace dicxx;
    return module(make<Handler>());
}

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        // a key, two implementations, chosen by the axis
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        // a value, a closure, a modification
        make<Config>().from_value(Config{"db.internal/app", 8}),
        make<Logger>().from([] { return Logger{"["}; }),
        modify<Logger>().by([](Logger& logger, const Config& config) { logger.prefix += config.dsn + "] "; }),
        // a set: one element always, one only when live
        many<Check>().add<RepositoryCheck>().add<DiskCheck>().tagged(Mode::live),
        // what lives for one request, with the request supplied by the caller
        make_subcontext<Handler>(requests()).local<Request>(),
        // assisted injection: the caller gives the customer and the amount
        make<std::function<Invoice(std::string, int)>>().from(factory<Invoice(std::string, int)>(&make_invoice)),
        make<Service>());
}

#if DICXX_DEFINE_STATIC
// every activation gives a plan for the Service: established by the compiler
constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);

// one plan, made by the compiler
constexpr dicxx::StaticPlan production = dicxx::plan_static(app, dicxx::Activation{Repo::prod, Mode::live}, dicxx::roots<Service>());
static_assert(production.ok(), production.message());
#else
// verify_static and plan_static keep what they compute in static storage, which the frontend
// without static reflection cannot: verification and planning run during constant evaluation all
// the same
static_assert(dicxx::verify(app(), dicxx::Verification().roots<Service>()).ok());
static_assert(dicxx::plan(app(), dicxx::Activation{Repo::prod, Mode::live}, dicxx::roots<Service>()).has_value());
#endif

}  // namespace tour

namespace {

using namespace dicxx;
using namespace tour;

}  // namespace

TEST(keys_and_choices) {
    CHECK_EQ(key_of<Repository>().to_string(), "tour::Repository");
    CHECK_EQ(key_of<std::string>("dsn").to_string(), "std::string@dsn");
    CHECK(key_of<std::string>("dsn") == key_of<std::string>().named("dsn"));
    CHECK(!(key_of<std::string>("dsn") == key_of<std::string>()));
    CHECK_EQ(Choice(Repo::dummy).to_string(), "repo:dummy");
    CHECK_EQ((Activation{Repo::prod, Mode::test}).to_string(), "Mode:test, repo:prod");
    const auto read = parse_activation<Repo, Mode>("repo:dummy Mode:live");
    REQUIRE(read.has_value());
    CHECK(*read == (Activation{Repo::dummy, Mode::live}));
}

TEST(functoids) {
    auto invoice = functoid<&make_invoice>();
    CHECK_EQ(invoice.provider().to_string(), "tour::make_invoice(tour::Repository, std::string, int) -> tour::Invoice");
    CHECK_EQ(constructor<Postgres>().provider().to_string(), "tour::Postgres(tour::Config) -> tour::Postgres");
    auto pool = functoid([](const Config& config) { return config.pool; });
    auto doubled = pool.map([](int size) { return size * 2; });
    auto both = pool.zip(identity<Logger>());
    CHECK_EQ(doubled.provider().params().size(), std::size_t{1});
    CHECK_EQ(both.provider().params().size(), std::size_t{2});
}

TEST(plan_and_produce) {
    Injector injector;
    auto plan = injector.plan(app(), Activation{Repo::dummy, Mode::test}, roots<Service>());
    REQUIRE(plan.has_value());
    // only what the Service needs under this activation: no Postgres, no Config for it... the Logger
    // needs the Config, so that one is there
    CHECK(plan->step(key_of<Repository>()) != nullptr);
    CHECK(plan->to_string().find("tour::InMemory") != std::string::npos);
    CHECK(plan->to_string().find("tour::Postgres") == std::string::npos);

    auto locator = injector.produce(*plan);
    REQUIRE(locator.has_value());
    Service& service = locator->get<Service>();
    CHECK_EQ(service.repository->describe(), "memory");
    CHECK_EQ(service.checks->size(), std::size_t{1});
    CHECK(locator->find<Postgres>() == nullptr);

    // a request: its own components, made and destroyed around the call
    Request request{"/orders"};
    auto answer = service.handlers->run([](Handler& handler) { return handler.answer; }, local(request));
    REQUIRE(answer.has_value());
    CHECK_EQ(*answer, "[db.internal/app] /orders from memory");

    // assisted injection
    const Invoice invoice = service.invoices("alice", 100);
    CHECK_EQ(invoice.customer + ":" + std::to_string(invoice.amount) + ":" + invoice.from, "alice:100:memory");

    CHECK(locator->close().empty());
}

TEST(run_takes_its_roots_from_the_function) {
    auto described = Injector().run(app(), Activation{Repo::prod, Mode::live},
                                    [](Repository& repository, const Set<Check>& checks) {
                                        return repository.describe() + ", " + std::to_string(checks.size()) + " checks";
                                    });
    REQUIRE(described.has_value());
    CHECK_EQ(*described, "postgres at db.internal/app, 2 checks");
}

TEST(what_goes_wrong_is_a_value) {
    // no choice on the axis that decides the repository
    auto undecided = plan(app(), Activation{Mode::test}, roots<Service>());
    REQUIRE(!undecided.has_value());
    REQUIRE(!undecided.error().issues.empty());
    CHECK(undecided.error().issues[0].kind == IssueKind::conflicting_bindings);
    CHECK(undecided.error().to_string().find("conflicting bindings: tour::Repository") != std::string::npos);

    // a module with a hole: the Config is gone
    const Module broken = module(make<Repository>().tagged(Repo::prod).from<Postgres>(),
                                 make<Repository>().tagged(Repo::dummy).from<InMemory>());
    const Report report = verify(broken, Verification().roots<Repository>());
    CHECK(!report.ok());
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK_EQ(report.failures[0].counterexample.to_string(), "repo:prod");
    // with that assembly excluded, what is left is fine
    CHECK(verify(broken, Verification().roots<Repository>().exclude(Repo::prod).allow_unused()).ok());
}

#if DICXX_DEFINE_STATIC
TEST(a_plan_of_the_compiler_is_executed_at_run_time) {
    auto plan = production.thaw(app());
    REQUIRE(plan.has_value());
    auto locator = Injector().produce(*plan);
    REQUIRE(locator.has_value());
    CHECK_EQ(locator->get<Service>().repository->describe(), "postgres at db.internal/app");
    CHECK_EQ(locator->get<Service>().checks->size(), std::size_t{2});
}
#endif
