// The annotations (P3394) that the library reads from the declarations of an application.
#pragma once

#include "dicxx/version.hpp"

#include <meta>
#include <string_view>

namespace dicxx {

// named makes a constructor parameter, a function parameter or a data member of an aggregate
// depend on the component with that name:
//
//     Replication(Database& primary, [[=dicxx::named("replica")]] Database& replica);
//
// On an enum that serves as an axis, and on its enumerators, it replaces the identifier as the
// name of the axis or of the choice.
struct named {
    const char* value;
    consteval explicit named(std::string_view text) : value(std::define_static_string(text)) {
        if (text.empty()) {
            throw "dicxx::named needs a name that is not empty";
        }
    }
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

}  // namespace dicxx
