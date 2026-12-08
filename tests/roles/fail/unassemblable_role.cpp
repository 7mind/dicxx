// A role application with a role that cannot be assembled under some activation does not compile
// when its check is asserted, and the compiler prints the report: the dependency that the role
// lacks, the path to it from the role, the binding that needs it and a counterexample. The build
// checks that text, with the line of the binding of shop::Storage in it; see ../CMakeLists.txt.
//
// With ROLES_CHECK_EXCLUDES_THE_HOLE the check leaves out the choice under which the hole shows,
// and the same file compiles and runs: that is the control.
#include <string>

#include "dicxx/roles/roles.hpp"

namespace shop {

// the axis has its name from an annotation, and without static reflection from a declaration
#if DICXX_REFLECTION
enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
#else
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
#endif

struct Dsn {
    std::string value;
};
struct Storage {
    virtual ~Storage() = default;
};
struct Postgres : Storage {
    explicit Postgres(const Dsn&) {}
};
struct Memory : Storage {};

// Migrate is a task that needs the storage; Ping is one that needs nothing.
struct Migrate {
    explicit Migrate(Storage&) {}
    void start(const dicxx::cli::EntrypointArgs&) {}
};
struct Ping {
    void start(const dicxx::cli::EntrypointArgs&) {}
};

// The production storage needs a DSN, and nothing binds one.
constexpr dicxx::roles::App application() {
    using namespace dicxx;
    return roles::App{
        .name = "shop",
        .module = module(make<Storage>().tagged(Repo::prod).from<Postgres>(),
                         make<Storage>().tagged(Repo::dummy).from<Memory>(),
                         make<Migrate>(),
                         make<Ping>()),
        .roles = roles::Roles(roles::task<Migrate>(roles::Descriptor{.id = "migrate"}),
                              roles::task<Ping>(roles::Descriptor{.id = "ping"}), roles::bundled()),
    };
}

constexpr dicxx::roles::CheckConfig every_role() {
#ifdef ROLES_CHECK_EXCLUDES_THE_HOLE
    return dicxx::roles::CheckConfig{.exclude_activations = "repo:prod"};
#else
    return dicxx::roles::CheckConfig{};
#endif
}

constexpr dicxx::StaticReport wiring = dicxx::roles::check_static(application, every_role());
static_assert(wiring.ok, wiring.message);

}  // namespace shop

int main() { return shop::wiring.ok ? 0 : 1; }
