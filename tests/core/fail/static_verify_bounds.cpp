// A static_assert on the report of verify_static must stop the compilation also when verification
// proved nothing: when its budget ran out, and when its exclusions left nothing to verify.
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;

enum class Mode { test, prod };
enum class Region { eu, us };

struct Config {
    int port = 80;
};
struct Server {
    explicit Server(const Config&) {}
};

constexpr Module app() {
    return module(make<Server>(), make<Config>().tagged(Mode::test).from_value(Config{1}),
                  make<Config>().tagged(Mode::prod, Region::eu).from_value(Config{2}),
                  make<Config>().tagged(Mode::prod, Region::us).from_value(Config{3}));
}

#if defined(BOUNDS_BUDGET)
// one pair of a key and a partial activation is not enough for this module
constexpr StaticReport report = verify_static(app, Verification().roots<Server>().budget(1));
#elif defined(BOUNDS_SEARCH_BUDGET)
// one step is not enough to find an activation that these exclusions permit
constexpr StaticReport report = verify_static(
    app, Verification().roots<Server>().exclude(Mode::prod, Region::eu).exclude(Mode::test, Region::us).search_budget(1));
#elif defined(BOUNDS_VACUOUS)
constexpr StaticReport report = verify_static(app, Verification().roots<Server>().exclude(Mode::test).exclude(Mode::prod));
#else
// the control: the same module, verified whole
constexpr StaticReport report = verify_static(app, Verification().roots<Server>());
#endif
static_assert(report.ok, report.message);

}  // namespace

int main() { return 0; }
