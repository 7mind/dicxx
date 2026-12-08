// The annotations (P3394) that the library reads from the declarations of an application, and
// what a class declares instead where there are none: the member alias dicxx_inject.
#pragma once

#include "dicxx/version.hpp"

#include <cstddef>
#if DICXX_REFLECTION
#include <meta>
#endif
#include <string_view>

namespace dicxx {

// named makes a constructor parameter, a function parameter or a data member of an aggregate
// depend on the component with that name:
//
//     Replication(Database& primary, [[=dicxx::named("replica")]] Database& replica);
//
// On an enum that serves as an axis, and on its enumerators, it replaces the identifier as the
// name of the axis or of the choice.
//
// Without static reflection nothing reads an annotation, and "[[=dicxx::named(...)]]" is no syntax
// that the compiler knows. The three annotations stay declared for code that names them.
struct named {
    const char* value;
#if DICXX_DEFINE_STATIC
    consteval explicit named(std::string_view text) : value(std::define_static_string(text)) {
        if (text.empty()) {
            throw "dicxx::named needs a name that is not empty";
        }
    }
#else
    // text must be in static storage: a literal.
    consteval explicit named(std::string_view text) : value(text.data()) {
        if (text.empty()) {
            throw "dicxx::named needs a name that is not empty";
        }
    }
#endif
};

// inject marks the constructor to use when a class has several:
//
//     [[=dicxx::inject]] Server(Config& config, Logger& log);
struct inject_t {};
inline constexpr inject_t inject{};

// no_choice keeps an enumerator out of the choices of its axis: a counter, a sentinel, or a value
// that is kept for another purpose.
//
//     enum class Mode { test, prod, count [[=dicxx::no_choice]] };
struct no_choice_t {};
inline constexpr no_choice_t no_choice{};

namespace detail {

// NameLiteral carries the text of a literal as a template argument.
template <std::size_t Size> struct NameLiteral {
    char text[Size]{};
    consteval NameLiteral(const char (&literal)[Size]) noexcept {
        for (std::size_t i = 0; i < Size; ++i) {
            text[i] = literal[i];
        }
    }
};

}  // namespace detail

// dicxx_inject is the name of a public member alias with which a class says how it is constructed
// from components, without an annotation and for every compiler: a function type whose parameters
// are those of the constructor to use. The result type says nothing; void is what one writes.
//
//     class Server {
//       public:
//         using dicxx_inject = void(const Config&, Logger&);
//
//         Server(const Config& config, Logger& log);
//         explicit Server(int port);
//     };
//
// The alias takes precedence over everything else that is known about the constructors of the
// class, also over dicxx::inject. With static reflection the class must declare a public
// constructor with exactly these parameter types; without, it must be constructible from them.
// A class that is derived from one with the alias inherits it, and declares its own.
//
// In an aggregate the alias names no constructor: its parameters are the types of the data
// members, in their order, and its only use is to say which of them receive named components.
//
// NamedParameter<P, "name"> stands in that function type for a parameter of the type P that
// receives the component with that name: what dicxx::named says on the parameter itself.
//
//     using dicxx_inject = void(Database& primary, dicxx::NamedParameter<Database&, "replica"> replica);
template <class P, detail::NameLiteral Name> struct NamedParameter {};

}  // namespace dicxx
