// A program whose wiring has a hole does not compile, and the compiler prints the report of the
// verification: the kind of the defect, the key, the path to it, the binding that needs it and a
// counterexample. The build checks that text, with the line of the binding of app::DB in it; see
// static_verify_fail.cmake.
//
// With STATIC_VERIFY_FORBIDS_THE_HOLE the verification excludes the combination in which the hole
// shows, and the same file compiles: that is the control.
#include "core/verify_app.hpp"
#include "dicxx/dicxx.hpp"

namespace {

// application is verifiedApp of verify_test.go of Gore (github.com/7mind/gore, MIT licence) at
// revision 742f5dd: the configuration of the database exists only where the scene is managed.
constexpr dicxx::Module application() {
    using namespace dicxx;
    return module(
        make<app::Repository>().tagged(app::Repo::prod).from<app::SqlRepository>(),
        make<app::Repository>().tagged(app::Repo::dummy).from<app::MemoryRepository>(),
        make<app::DB>(),
        make<app::DBConfig>().tagged(app::Scene::managed).from<&app::managed_config>(),
        make<app::Orders>(),
        make<app::Logger>().tagged(app::World::real).from<&app::real_logger>(),
        make<app::Logger>().tagged(app::World::mock).from<&app::mock_logger>());
}

constexpr dicxx::Verification orders() {
#ifdef STATIC_VERIFY_FORBIDS_THE_HOLE
    return dicxx::Verification().roots<app::Orders>().exclude(app::Repo::prod, app::Scene::provided);
#else
    return dicxx::Verification().roots<app::Orders>();
#endif
}

constexpr dicxx::StaticReport wiring = dicxx::verify_static(application, orders());
static_assert(wiring.ok, wiring.message);

}  // namespace

int main() { return 0; }
