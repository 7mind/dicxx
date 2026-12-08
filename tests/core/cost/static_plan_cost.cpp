// What plan_static costs the compiler does not follow the name of the source file.
//
// The test gives this file a name of 2,000 characters and compiles it with a limit on the
// operations of constant evaluation of a few times what the plan needs (static_plan_cost.cmake).
// When plan_static rendered the plan it had made, every step walked and copied the name of the
// file of its definition, and this file needed several times the limit. The text of a plan is
// made when the program runs, by Plan::to_string of the thawed plan.
#line 9 DICXX_TEST_FILE_NAME
#include "dicxx/dicxx.hpp"

namespace cost {

enum class Mode { test, prod };

struct Config {
    int port;
};
struct Clock {};
struct Log {
    explicit Log(const Clock&) {}
};
struct Database {
    Database(const Config&, const Log&) {}
};
struct Cache {
    Cache(const Config&, const Log&) {}
};
struct Check {
    const char* name;
};
struct Users {
    Users(const Database&, const Cache&) {}
};
struct Orders {
    Orders(const Database&, const Users&, const Log&) {}
};
struct Billing {
    Billing(const Orders&, const Users&, const Clock&) {}
};
struct Monitor {
    explicit Monitor(const dicxx::Set<Check>&) {}
};
struct Server {
    Server(const Orders&, const Billing&, const Monitor&, const Config&) {}
};

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        make<Config>().tagged(Mode::prod).from_value(Config{80}),
        make<Config>().tagged(Mode::test).from_value(Config{8080}),
        make<Clock>(),
        make<Log>(),
        make<Database>(),
        make<Cache>(),
        make<Users>(),
        make<Orders>(),
        make<Billing>(),
        make<Monitor>(),
        make<Server>(),
        many<Check>().add_value(Check{"database"}).add_value(Check{"cache"}));
}

constexpr dicxx::StaticPlan production = dicxx::plan_static(app, {Mode::prod}, dicxx::roots<Server>());
static_assert(production.ok(), production.message());

}  // namespace cost

int main() { return 0; }
