// One of the two units of the names test; see names_types.hpp.
#include <cstddef>
#include <string>
#include <type_traits>

// by the path that every other file would use
#include "core/tu/names_types.hpp"

namespace {
// the default argument is left out: the first mention of the type in this unit
using Mentioned = named::Cache<named::UserRecord>;
inline constexpr std::size_t first_mention = sizeof(Mentioned);
}  // namespace

#include "core/tu/names.hpp"

namespace names_first {

namespace {

static_assert(first_mention > 0);

using Closure = std::remove_const_t<decltype(named::make_service)>;

// what this unit prints, as characters of its own
template <class T>
constexpr auto printed = named::copied<dicxx::detail::type_name<T>().size()>(dicxx::detail::type_name<T>());

template <class T, class Made> named::Said said(const dicxx::Functoid<Made>& functoid, const dicxx::Module& module) {
    using namespace dicxx;
    return {std::string(printed<T>.data(), printed<T>.size()), std::string(detail::type_name<T>()), std::string(type_id<T>().name()),
            functoid.provider().to_string(), plan(module, Activation{}, roots<Made>()).value().to_string()};
}

}  // namespace

// This unit lets the library read the constructor and the call operator. The other unit says both
// itself, so that the two units have no function of the library in common that has a name in it:
// such a function is one for the program, and reads the name in one way.

named::Said cache() {
    using namespace dicxx;
    return said<Mentioned>(constructor<Mentioned>(), module(make<Mentioned>()));
}

named::Said closure() {
    using namespace dicxx;
    return said<Closure>(functoid(named::make_service), module(make<named::Config>().from_value(named::Config{}),
                                                               make<named::Service>().from(named::make_service)));
}

}  // namespace names_first
