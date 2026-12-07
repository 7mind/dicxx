// Key: what a component is asked for by.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "dicxx/detail/text.hpp"
#include "dicxx/type_id.hpp"

namespace dicxx {

// Key identifies a component: its type and, optionally, a name that tells apart several components
// of one type.
//
// The type is an object type without qualifiers. An interface and its implementation, a class and
// a smart pointer to it, and two instantiations of a template are all different keys.
struct Key {
    TypeId type;
    std::string name;

    constexpr bool operator==(const Key&) const = default;

    // named returns the key of the same type with the given name.
    constexpr Key named(std::string_view new_name) const { return Key{type, detail::text(new_name)}; }

    constexpr std::uint64_t hash() const noexcept { return detail::fnv1a(name, type.hash() ^ 0x9E3779B97F4A7C15ULL); }

    // to_string renders the key as "type" or "type@name".
    constexpr std::string to_string() const {
        std::string out = detail::text(type.name());
        if (!name.empty()) {
            out += '@';
            out += name;
        }
        return out;
    }
};

// component_type is satisfied by the types a key can have.
template <class T>
concept component_type = std::is_object_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T>;

// key_of returns the unnamed key of T, or the key of T with a name.
template <component_type T> constexpr Key key_of() { return Key{type_id<T>(), {}}; }
template <component_type T> constexpr Key key_of(std::string_view name) { return Key{type_id<T>(), detail::text(name)}; }

}  // namespace dicxx
