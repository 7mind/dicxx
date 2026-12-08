// What the compiler prints when what it computed does not fit where it is kept: the frontend
// without static reflection keeps the text of a StaticReport and the tables of a StaticPlan in the
// object itself (static_capacity.cmake compiles this file with DICXX_NO_REFLECTION and with small
// capacities).
//
//   CAPACITY_REPORT  a static_assert on a report that was cut: the start of the report, and the
//                    line that says that the rest is missing;
//   CAPACITY_PLAN    a static_assert on a plan that needs larger tables: what it needs.
#include "dicxx/dicxx.hpp"

namespace app {

struct Config {
    int port = 80;
};
struct Logger {
    explicit Logger(const Config&) {}
};
struct Database {
    Database(const Config&, Logger&) {}
};
struct Cache {
    Cache(Database&, Logger&) {}
};
struct Server {
    Server(Database&, Cache&, Logger&) {}
};

enum class Mode { test, prod };

constexpr dicxx::Module whole() {
    using namespace dicxx;
    return module(make<Config>().from_value(Config{}), make<Logger>(), make<Database>(), make<Cache>(), make<Server>());
}

// nothing makes the configuration
constexpr dicxx::Module without_config() {
    using namespace dicxx;
    return module(make<Logger>(), make<Database>(), make<Cache>(), make<Server>());
}

#if defined(CAPACITY_REPORT)
constexpr dicxx::StaticReport wiring = dicxx::verify_static(without_config, dicxx::Verification().roots<Server>());
static_assert(wiring.ok, wiring.message);
#elif defined(CAPACITY_PLAN)
constexpr dicxx::StaticPlan production = dicxx::plan_static(whole, {Mode::prod}, dicxx::roots<Server>());
static_assert(production.ok(), production.message());
#else
#error "define the case to compile"
#endif

}  // namespace app

int main() { return 0; }
