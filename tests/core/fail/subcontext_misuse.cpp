// Misuse of subcontexts that the library refuses at compile time. Each case is compiled on its
// own, with its macro defined, and the build checks the text of the diagnostic.
//
// The two extractors are mistakes that TestSubcontextDefinitions of Gore (github.com/7mind/gore,
// MIT licence, subcontext_test.go at revision 742f5dd) expects as definition errors.
#include <string>

#include "core/subcontext_fixtures.hpp"
#include "dicxx/dicxx.hpp"

namespace misuse {

using namespace dicxx;
using namespace fixtures;

constexpr Module made() { return module(make<int>().from_value(1)); }

constexpr Module requests() { return module(make<LocalService>().from<LocalServiceGood>()); }

// served is a module whose subcontext gets its argument from the caller of a run; unserved is the
// same module without the local dependency, so that nothing binds the argument.
constexpr Module served() {
    return module(make<GlobalServiceDependency>(), make<GlobalService>(),
                  make_subcontext<int>(requests()).extract_with(&local_sum).local<Arg>());
}
constexpr Module unserved() {
    return module(make<GlobalServiceDependency>(), make<GlobalService>(),
                  make_subcontext<int>(requests()).extract_with(&local_sum));
}

#if defined(MISUSE_EXTRACTOR_OF_ANOTHER_TYPE)
// "extractor of another type"
const auto definition = make_subcontext<int>(made()).extract_with([] { return std::string(); });
#elif defined(MISUSE_EXTRACTOR_THAT_IS_NO_FUNCTION)
// "extractor that is no function"
const auto definition = make_subcontext<int>(made()).extract_with(42);
#elif defined(MISUSE_RUN_RETURNS_WHAT_CANNOT_BE_MOVED)
// the result of the function of a run leaves the run, so it is a value that can be moved
struct Pinned {
    Pinned() = default;
    Pinned(const Pinned&) = delete;
    Pinned& operator=(const Pinned&) = delete;
};
bool pinned(const Subcontext<int>& sub) {
    return sub.run([](int&) { return Pinned(); }).has_value();
}
#elif defined(MISUSE_RUN_RETURNS_A_REFERENCE)
// a reference would refer to a component that is gone when the run ends
int& escaped(const Subcontext<int>& sub) {
    return *sub.run([](int& value) -> int& { return value; });
}
#elif defined(MISUSE_UNVERIFIED)
// the program does not compile, and the compiler prints the report
constexpr StaticReport wiring = verify_static(unserved, Verification().roots<Subcontext<int>>());
static_assert(wiring.ok, wiring.message);
#elif defined(MISUSE_NONE)
const auto definition = make_subcontext<int>(made()).extract_with([](int value) { return value; });
int copied(const Subcontext<int>& sub) {
    return sub.run([](int& value) { return value; }).value();
}
#if DICXX_DEFINE_STATIC
constexpr StaticReport wiring = verify_static(served, Verification().roots<Subcontext<int>>());
static_assert(wiring.ok, wiring.message);
#else
// verify_static keeps its report in static storage, which the frontend without static reflection
// cannot: the verification runs during constant evaluation all the same
static_assert(verify(served(), Verification().roots<Subcontext<int>>()).ok());
#endif
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return 0; }
