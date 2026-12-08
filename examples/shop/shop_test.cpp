// The shop under each of its assemblies. After examples/shop/shop_test.go of Gore.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <chrono>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "module.hpp"

namespace {

using namespace dicxx;
using namespace std::chrono;

const shop::FixedClock noon(sys_days{2026y / December / 6} + 12h);
const shop::Request alice{"req-1", shop::Order{"o-1", "alice", 100}};

// settings binds what the surroundings give the application in a test.
Module settings(std::ostream& log) {
    return module(make<std::ostream>().from_reference(log), make<shop::FixedClock>().from_value(noon));
}

// PaymentService plays the payment service, inside the process.
class PaymentService final : public shop::HttpClient {
  public:
    std::expected<shop::HttpResponse, shop::Error> get(const std::string& url) override {
        if (url == "http://payments.test/health") {
            return shop::HttpResponse{200, ""};
        }
        return shop::HttpResponse{404, "not found"};
    }
    std::expected<shop::HttpResponse, shop::Error> post(const std::string& url, const std::string& form) override {
        if (url != "http://payments.test/charge") {
            return shop::HttpResponse{404, "not found"};
        }
        // customer=<name>&amount=<number>
        const std::size_t separator = form.find("&amount=");
        return shop::HttpResponse{200, "pay-" + form.substr(9, separator - 9) + "-" + form.substr(separator + 8)};
    }
};

// ScratchDir is a directory of the test, removed with it.
class ScratchDir {
  public:
    ScratchDir() {
        std::string name = (std::filesystem::temp_directory_path() / "shop-test-XXXXXX").string();
        REQUIRE(::mkdtemp(name.data()) != nullptr);
        path = name;
    }
    ~ScratchDir() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::filesystem::path path;
};

bool contains(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

// error_of is empty for an outcome that has a value, and the rendered error otherwise: compared
// with the empty text, a failing check shows what went wrong.
template <class Outcome> std::string error_of(const Outcome& outcome) {
    return outcome.has_value() ? std::string() : outcome.error().to_string();
}
std::string error_of(const Report& report) { return report.ok() ? std::string() : report.to_string(); }

}  // namespace

// Production: orders in files, payments over HTTP, and a data directory that the application
// creates and removes itself.
TEST(production_assembly) {
    std::ostringstream log;
    PaymentService payments;
    const Module assembled =
        module(shop::app(), settings(log), make<std::string>().named("payments-url").from_value("http://payments.test"),
               make<shop::HttpClient>().from_reference(payments));
    const Activation activation{shop::Repo::prod, shop::World::real, shop::Scene::managed};

    std::filesystem::path dir;
    auto ran = Injector().run(assembled, activation, [&](shop::Server& server, const shop::DataDir& data) {
        dir = data.path;
        auto receipt = server.handle(alice);
        REQUIRE(receipt.has_value());
        CHECK_EQ(receipt->payment_id, "pay-alice-100");
        CHECK(shop::SystemClock().now() - receipt->at < minutes(1));
        // the order is in a file while the application runs
        CHECK(std::filesystem::exists(dir / "o-1.order"));
        // the same order again is refused, by the service that all requests share
        CHECK(!server.handle(shop::Request{"req-2", alice.order}).has_value());
        const auto health = server.health();
        // repository, data directory and payments
        REQUIRE_EQ(health.size(), std::size_t{3});
        for (const auto& [name, result] : health) {
            CHECK(result.has_value());
        }
    });
    CHECK_EQ(error_of(ran), "");
    // the application created the directory and removed it when it was done
    CHECK(!dir.empty());
    CHECK(!std::filesystem::exists(dir));
    for (std::string_view line : {
             R"(msg="data directory created" app=shop dir=)",
             R"(msg="order placed" app=shop request=req-1 order=o-1 payment=pay-alice-100)",
             R"(msg="order refused" app=shop request=req-2 order=o-1)",
             R"(msg="data directory removed" app=shop dir=)",
         }) {
        // a failure shows the line that is missing and the whole log
        CHECK_EQ(contains(log.str(), line) ? "" : std::string(line) + " is not in the log:\n" + log.str(), "");
    }
}

// Integration test: the real repository against a directory that the test provides, and no
// payments.
TEST(integration_assembly) {
    ScratchDir scratch;
    std::ostringstream log;
    const Module assembled = module(shop::app(), settings(log), make<std::string>().named("data-dir").from_value(scratch.path.string()));
    const Activation activation{shop::Repo::prod, shop::World::mock, shop::Scene::provided};

    auto ran = Injector().run(assembled, activation, [&](shop::Server& server, shop::RecordingGateway& payments) {
        auto receipt = server.handle(alice);
        REQUIRE(receipt.has_value());
        CHECK(receipt->at == noon.now());
        CHECK_EQ(receipt->payment_id, "recorded-1");
        CHECK(payments.charges == std::vector<std::string>{"alice:100"});
        // repository and data directory
        CHECK_EQ(server.health().size(), std::size_t{2});
    });
    CHECK_EQ(error_of(ran), "");
    // the directory is not the application's: it stays, with the order in it
    CHECK(std::filesystem::exists(scratch.path / "o-1.order"));

    // a directory that does not exist is refused when the application starts
    const Module nowhere =
        module(shop::app(), settings(log), make<std::string>().named("data-dir").from_value((scratch.path / "nowhere").string()));
    auto refused = Injector().run(nowhere, activation, [](shop::Server&) {});
    REQUIRE(!refused.has_value());
    const auto* failure = std::get_if<ProvisioningError>(&refused.error().cause);
    REQUIRE(failure != nullptr);
    CHECK(failure->key == key_of<shop::DataDir>());
    CHECK(contains(failure->to_string(), "is not a directory"));
}

// Unit test: nothing outside the process. The scene is left open, because without the file
// repository nothing depends on it.
TEST(unit_assembly) {
    std::ostringstream log;
    const Module assembled = module(shop::app(), settings(log));
    const Activation activation{shop::Repo::dummy, shop::World::mock};
    Injector injector;

    auto plan = injector.plan(assembled, activation, roots<shop::Server>());
    REQUIRE_EQ(error_of(plan), "");
    // only what this assembly needs is in the plan
    CHECK(plan->step(key_of<shop::DataDir>()) == nullptr);
    CHECK(plan->step(key_of<shop::HttpGateway>()) == nullptr);
    CHECK(plan->step(key_of<shop::HttpClient>()) == nullptr);
    CHECK(plan->step(key_of<shop::OrderService>()) != nullptr);

    auto locator = injector.produce(*plan);
    REQUIRE(locator.has_value());
    shop::Server& server = locator->get<shop::Server>();
    auto receipt = server.handle(alice);
    REQUIRE(receipt.has_value());
    CHECK_EQ(receipt->to_string(), "order o-1 for alice: 100 paid (recorded-1) at 2026-12-06T12:00:00Z");
    const auto health = server.health();
    REQUIRE_EQ(health.size(), std::size_t{1});
    CHECK_EQ(health[0].first, "repository");
    CHECK(health[0].second.has_value());
    CHECK_EQ(log.str(), "level=INFO msg=\"order placed\" app=shop request=req-1 order=o-1 payment=recorded-1\n");

    // which repository to use cannot be left open: the plan would depend on it
    auto undecided = injector.plan(assembled, Activation{shop::World::mock}, roots<shop::Server>());
    REQUIRE(!undecided.has_value());
    REQUIRE(!undecided.error().issues.empty());
    CHECK(undecided.error().issues[0].kind == IssueKind::conflicting_bindings);
    CHECK(undecided.error().issues[0].key == key_of<shop::OrderRepository>());
}

// The application is valid under every activation, given the settings. module.hpp has the
// compiler check this; here the same question is asked when the program runs.
TEST(every_assembly_is_valid) {
    const Report report = verify(shop::app(), shop::with_settings(Verification().roots<shop::Server>()));
    CHECK_EQ(error_of(report), "");
#if DICXX_DEFINE_STATIC
    CHECK(shop::wiring.ok);
    CHECK_EQ(std::string(shop::wiring.message), report.to_string());
#endif
}

// A mistake that shows under one combination of choices only: the application is no longer told
// how to use a directory that is given to it.
TEST(a_broken_assembly_is_found_with_a_counterexample) {
    const Module broken = shop::app().overridden_by(module(make<shop::DataDir>().tagged(shop::Scene::managed).from<shop::TempDataDir>()));
    const Verification root = shop::with_settings(Verification().roots<shop::Server>());
    const Report report = verify(broken, root);
    CHECK(!report.ok());
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    const VerificationFailure& failure = report.failures[0];
    CHECK(failure.issue.kind == IssueKind::missing_binding);
    CHECK(failure.issue.key == key_of<shop::DataDir>());
    CHECK_EQ(failure.under.to_string(), "repo:prod, scene:provided");

    // the counterexample is an activation to reproduce the failure with
    ScratchDir scratch;
    std::ostringstream log;
    PaymentService payments;
    const Module assembled =
        module(broken, settings(log), make<std::string>().named("data-dir").from_value(scratch.path.string()),
               make<std::string>().named("payments-url").from_value("http://payments.test"),
               make<shop::HttpClient>().from_reference(payments));
    auto planned = plan(assembled, failure.counterexample, roots<shop::Server>());
    REQUIRE(!planned.has_value());
    REQUIRE(!planned.error().issues.empty());
    CHECK(planned.error().issues[0].key == key_of<shop::DataDir>());

    // if that combination is not supported, say so, and the rest is verified
    const Report excluded = verify(broken, root.exclude(shop::Repo::prod, shop::Scene::provided));
    CHECK_EQ(error_of(excluded), "");
}
