// What a class declares about its construction with the member alias dicxx_inject
// (dicxx/annotations.hpp). Both frontends read it in the same way: no reflection is needed.
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <type_traits>

#include "dicxx/annotations.hpp"
#include "dicxx/detail/reflect.hpp"

namespace dicxx::detail {

// declares_injection holds for a class with a public member type of the name dicxx_inject.
template <class T>
concept declares_injection = requires { typename T::dicxx_inject; };

// DeclaredParameter reads one parameter of the function type: the type of the parameter of the
// constructor, and the name of the component that it receives or the empty text.
template <class Q> struct DeclaredParameter {
    using Type = Q;
    static constexpr const char* name = "";
};
template <class P, NameLiteral Name> struct DeclaredParameter<NamedParameter<P, Name>> {
    static_assert(Name.text[0] != '\0', "dicxx: dicxx::NamedParameter needs a name that is not empty");
    using Type = P;
    static constexpr const char* name = Name.text;
};

// DeclaredSignature reads the function type.
template <class Signature> struct DeclaredSignature {
    static constexpr bool is_signature = false;
};
template <class R, class... Qs> struct DeclaredSignature<R(Qs...)> {
    static constexpr bool is_signature = true;
    using Params = TypeList<typename DeclaredParameter<Qs>::Type...>;
    static constexpr std::array<const char*, sizeof...(Qs)> names{DeclaredParameter<Qs>::name...};
};
template <class R, class... Qs> struct DeclaredSignature<R(Qs...) noexcept> : DeclaredSignature<R(Qs...)> {};

// as_parameter_t is the type of a data member as a function type has it as a parameter: a
// reference as it is, anything else without const.
template <class Member>
using as_parameter_t = std::conditional_t<std::is_reference_v<Member>, Member, std::remove_cv_t<Member>>;

// names_the_members reports whether the parameters of a declared function type are the data
// members of an aggregate, in their order.
template <class Params, class Members> inline constexpr bool names_the_members = false;
template <class... Ps, class... Ms>
inline constexpr bool names_the_members<TypeList<Ps...>, TypeList<Ms...>> =
    std::same_as<TypeList<Ps...>, TypeList<as_parameter_t<Ms>...>>;

}  // namespace dicxx::detail
