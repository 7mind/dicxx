// The shop. One program holds all eight assemblies, which the compiler has verified (the
// static_assert in module.hpp), and the command line chooses one when the program starts:
//
//     example_shop                                        the assembly of a unit test
//     example_shop "repo:prod world:real scene:managed"   production, in a directory of its own
//     example_shop "repo:prod scene:provided" /var/shop   orders in a directory that exists
//
// The program prints the plan of the assembly and handles two requests.
#include <chrono>
#include <iostream>
#include <print>
#include <string>

#include "module.hpp"

namespace {

// LocalPayments plays the payment service of the real world inside the process: the demonstration
// sends nothing anywhere.
class LocalPayments final : public shop::HttpClient {
  public:
    std::expected<shop::HttpResponse, shop::Error> get(const std::string&) override { return shop::HttpResponse{200, ""}; }
    std::expected<shop::HttpResponse, shop::Error> post(const std::string&, const std::string& form) override {
        // customer=<name>&amount=<number>
        const std::size_t separator = form.find("&amount=");
        const std::size_t name = std::string_view("customer=").size();
        return shop::HttpResponse{200, "pay-" + form.substr(name, separator - name) + "-" + form.substr(separator + 8)};
    }
};

}  // namespace

int main(int argc, char** argv) {
    using namespace dicxx;
    using namespace std::chrono;

    // Without arguments: orders in memory, payments recorded, a clock that stands still. The scene
    // is left open: without the file repository nothing depends on it.
    Activation activation{shop::Repo::dummy, shop::World::mock};
    if (argc > 1) {
        auto chosen = parse_activation<shop::Repo, shop::World, shop::Scene>(argv[1]);
        if (!chosen.has_value()) {
            std::println(stderr, "{}", chosen.error());
            return 2;
        }
        activation = *chosen;
    }

    // what the surroundings of the application supply: where the log goes, the time of the mocked
    // world, the payment service of the real one, and the directory of the provided scene
    const shop::FixedClock noon(sys_days{2026y / December / 6} + 12h);
    LocalPayments payments;
    Module settings = module(make<std::ostream>().from_reference(std::cout), make<shop::FixedClock>().from_value(noon),
                             make<shop::HttpClient>().from_reference(payments),
                             make<std::string>().named("payments-url").from_value(std::string("http://payments.local")));
    if (argc > 2) {
        settings = module(settings, make<std::string>().named("data-dir").from_value(std::string(argv[2])));
    }
    const Module assembled = module(shop::app(), settings);

    Injector injector;
    auto plan = injector.plan(assembled, activation, roots<shop::Server>());
    if (!plan.has_value()) {
        std::println(stderr, "{}", plan.error().to_string());
        return 1;
    }
    std::println("{}", plan->to_string());

    auto locator = injector.produce(*plan);
    if (!locator.has_value()) {
        std::println(stderr, "{}", locator.error().to_string());
        return 1;
    }
    shop::Server& server = locator->get<shop::Server>();
    const shop::Order order{"o-1", "alice", 100};
    for (const char* request : {"req-1", "req-2"}) {
        auto receipt = server.handle(shop::Request{request, order});
        std::println("{}", receipt.has_value() ? receipt->to_string() : "refused: " + receipt.error());
    }
    for (const auto& [name, result] : server.health()) {
        std::println("health of {}: {}", name, result.has_value() ? "ok" : result.error());
    }
#if DICXX_DEFINE_STATIC
    std::println("{}", shop::wiring.message);
#else
    // without verify_static there is no report of the compiler to print: the same verification
    // runs here
    std::println("{}", dicxx::verify(shop::app(), shop::with_settings(dicxx::Verification().roots<shop::Server>())).to_string());
#endif
    return 0;
}
