// Key: what a component is asked for by.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "dicxx/detail/rc.hpp"
#include "dicxx/detail/text.hpp"
#include "dicxx/type_id.hpp"

namespace dicxx {

namespace detail {

struct NameText final : Counted {
    std::string value;
    constexpr explicit NameText(std::string text) : value(std::move(text)) {}
};

}  // namespace detail

// Name is the name of a key: an immutable text, compared by what it says.
//
// Most keys have no name, and a key is copied wherever a plan, a step or a report mentions it. A
// name that is empty holds nothing, and the copies of a name share its text: during constant
// evaluation a std::string in every key is what most of the limits of the compiler were spent on.
class Name {
  public:
    constexpr Name() noexcept = default;
    constexpr explicit Name(std::string_view text)
        : text_(text.empty() ? detail::Rc<detail::NameText>() : detail::Rc<detail::NameText>::make(detail::text(text))) {}

    constexpr std::string_view view() const noexcept { return text_ ? std::string_view(text_->value) : std::string_view(); }
    constexpr operator std::string_view() const noexcept { return view(); }
    // str returns a copy of the text.
    constexpr std::string str() const { return detail::text(view()); }
    constexpr bool empty() const noexcept { return !text_; }
    constexpr std::size_t size() const noexcept { return view().size(); }

    friend constexpr bool operator==(const Name& a, const Name& b) noexcept { return a.view() == b.view(); }
    friend constexpr bool operator==(const Name& a, std::string_view b) noexcept { return a.view() == b; }

  private:
    detail::Rc<detail::NameText> text_;
};

// Key identifies a component: its type and, optionally, a name that tells apart several components
// of one type.
//
// The type is an object type without qualifiers. An interface and its implementation, a class and
// a smart pointer to it, and two instantiations of a template are all different keys.
struct Key {
    TypeId type;
    Name name;

    constexpr bool operator==(const Key&) const = default;

    // named returns the key of the same type with the given name.
    constexpr Key named(std::string_view new_name) const { return Key{type, Name(new_name)}; }

    constexpr std::uint64_t hash() const noexcept { return detail::fnv1a(name.view(), type.hash() ^ 0x9E3779B97F4A7C15ULL); }

    // to_string renders the key as "type" or "type@name".
    constexpr std::string to_string() const {
        std::string out = detail::text(type.name());
        if (!name.empty()) {
            out += '@';
            out += name.view();
        }
        return out;
    }
};

// component_type is satisfied by the types a key can have.
template <class T>
concept component_type = std::is_object_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T>;

// key_of returns the unnamed key of T, or the key of T with a name.
template <component_type T> constexpr Key key_of() { return Key{type_id<T>(), {}}; }
template <component_type T> constexpr Key key_of(std::string_view name) { return Key{type_id<T>(), Name(name)}; }

}  // namespace dicxx
