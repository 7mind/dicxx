// The shop, assembled for a unit test: orders in memory, payments recorded, a clock that stands
// still. The program prints the plan of that assembly and handles two requests.
#include <chrono>
#include <iostream>
#include <print>

#include "module.hpp"

int main() {
    using namespace dicxx;
    using namespace std::chrono;

    // what the surroundings of the application supply here: where the log goes, and the time
    const shop::FixedClock noon(sys_days{2026y / December / 6} + 12h);
    const Module settings = module(make<std::ostream>().from_reference(std::cout), make<shop::FixedClock>().from_value(noon));
    const Module assembled = module(shop::app(), settings);

    // the scene is left open: without the file repository nothing depends on it
    const Activation activation{shop::Repo::dummy, shop::World::mock};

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
    std::println("{}", shop::wiring.message);
    return 0;
}
