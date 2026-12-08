// One of the two units of the names test; see names_types.hpp.
#include <cstddef>
#include <string>
#include <type_traits>

// by another path to the same file
#include "core/tu/../tu/names_types.hpp"

namespace {
// the default argument is written out: the first mention of the type in this unit
using Mentioned = named::Cache<named::UserRecord, named::LeastRecentlyUsedEvictionPolicy>;
inline constexpr std::size_t first_mention = sizeof(Mentioned);
}  // namespace

#include "core/tu/names.hpp"

namespace names_second {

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

// This unit says the constructor and the signature of the call operator itself; see the other
// unit for why.

named::Said cache() {
    using namespace dicxx;
    return said<Mentioned>(constructor_with<Mentioned>(), module(make<Mentioned>().from(constructor_with<Mentioned>())));
}

named::Said closure() {
    using namespace dicxx;
    const auto declared = functoid<named::Service(const named::Config&)>(named::make_service);
    return said<Closure>(declared, module(make<named::Config>().from_value(named::Config{}), make<named::Service>().from(declared)));
}

}  // namespace names_second
