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
#if DICXX_REFLECTION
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

#else

// Without static reflection nothing reads an annotation. Clang 23 does not know the syntax. GCC 16
// knows it with and without -freflection: it looks at the expression and, without reflection in
// the library, nothing ever asks for the annotation (probes/annotation_without_reflection.cpp). A
// class that names a component with one would compile and be wired without the name. So the three
// are functions that are deleted here, and an annotation that names one does not compile. They
// have no other use.
void named(std::string_view) = delete(
    "dicxx::named is an annotation, and annotations are read with static reflection only; this is the frontend without "
    "it: name a parameter in the member alias dicxx_inject, 'using dicxx_inject = void(Database&, "
    "dicxx::NamedParameter<Database&, \"replica\">)', or with annotate_arg where the function is bound, and an axis or a "
    "choice in the function dicxx_axis");
void inject() = delete(
    "dicxx::inject is an annotation, and annotations are read with static reflection only; this is the frontend without "
    "it: say which constructor to use with the member alias dicxx_inject, 'using dicxx_inject = void(Config&, Logger&)'");
void no_choice() = delete(
    "dicxx::no_choice is an annotation, and annotations are read with static reflection only; this is the frontend "
    "without it: keep the enumerator out of the axis in the function dicxx_axis, 'return "
    "dicxx::AxisDeclaration<Repo>().no_choice(Repo::count)'");

#endif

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
