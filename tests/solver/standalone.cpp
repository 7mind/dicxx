// The solver without the rest of the library: this file is compiled as C++23 and without
// -freflection, so that the build fails when the solver starts to need either. It plans and
// verifies one problem, inside the compiler and in the running program.
#include <cstdio>

#include "dicxx/solver/verify.hpp"

#if defined(__cpp_impl_reflection)
#error "this file must be compiled without -freflection"
#endif
#if __cplusplus > 202302L
#error "this file must be compiled as C++23"
#endif

namespace {

using namespace dicxx::solver;

// keys: 0 Service, 1 Repository, 2 Config; one axis with the choices prod (0) and dummy (1)
constexpr Problem shop(bool with_config) {
    Problem p;
    p.axes = {2};
    p.keys = 3;
    p.is_set.assign(3, false);
    p.provided.assign(3, false);
    p.fallback.assign(3, none);
    p.bindings.push_back(Binding{0, Kind::define, {}, {1}});
    p.bindings.push_back(Binding{1, Kind::define, {{0, 0}}, {2}});
    p.bindings.push_back(Binding{1, Kind::define, {{0, 1}}, {}});
    if (with_config) {
        p.bindings.push_back(Binding{2, Kind::define, {}, {}});
    }
    p.roots = {0};
    return p;
}

constexpr bool plans(bool with_config, Index repo) { return solve(*compile(shop(with_config)), {repo})->ok(); }
constexpr bool verifies(bool with_config) { return verify(*compile(shop(with_config)))->ok(); }

static_assert(plans(true, 0) && plans(true, 1));
static_assert(!plans(false, 0) && plans(false, 1));
static_assert(verifies(true));
static_assert(!verifies(false));

}  // namespace

int main() {
    const auto compiled = compile(shop(false));
    const auto verdict = verify(*compiled);
    const bool as_expected = verdict.has_value() && verdict->findings.size() == 1 &&
                             verdict->findings[0].issue.kind == IssueKind::missing && verdict->findings[0].issue.key == 2 &&
                             verdict->findings[0].example == Activation{0} && verifies(true);
    std::printf("the solver alone, as C++%ld: %s\n", __cplusplus / 100 % 100, as_expected ? "as expected" : "WRONG");
    return as_expected ? 0 : 1;
}
