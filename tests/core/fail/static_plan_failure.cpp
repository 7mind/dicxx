// A plan that cannot be made during constant evaluation stops the compilation, with the planning
// error as the message of the static assertion.
#include "dicxx/dicxx.hpp"

namespace failing {

struct Config {
    int port;
};
struct Server {
    explicit Server(const Config&) {}
};

enum class Mode { test, prod };

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(make<Server>(), make<Config>().tagged(Mode::prod).from_value(Config{80}));
}

constexpr dicxx::StaticPlan for_tests = dicxx::plan_static(app, {Mode::test}, dicxx::roots<Server>());
static_assert(for_tests.ok(), for_tests.message());

}  // namespace failing

int main() { return 0; }
