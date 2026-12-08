// The version of the library, and the check that the compiler provides what the library is built
// on: with one of its two frontends, see dicxx/detail/config.hpp.
#pragma once

#include <version>

#define DICXX_VERSION_MAJOR 0
#define DICXX_VERSION_MINOR 1
#define DICXX_VERSION_PATCH 0

#include "dicxx/detail/config.hpp"

#if !defined(__cpp_exceptions)
#error "dicxx needs exceptions: it cannot be built with -fno-exceptions"
#endif

#if DICXX_REFLECTION

// The frontend with static reflection (P2996): GCC 16 or later with -std=c++26 -freflection.
#if !defined(__cpp_constexpr_exceptions) || __cpp_constexpr_exceptions < 202411L
#error "dicxx needs exceptions during constant evaluation (P3068)"
#endif
#if !defined(__cpp_lib_define_static) || __cpp_lib_define_static < 202506L
#error "dicxx needs std::define_static_string and std::define_static_array (P3491)"
#endif

#else

// The frontend without static reflection: what a compiler without P2996 gets, and what
// DICXX_NO_REFLECTION asks for. It was written with Clang 23 and GCC 16, both with -std=c++26.
//
// A compiler that has static reflection and was not asked for it does not get this frontend
// unasked. GCC 16 has reflection only with -freflection, and accepts an annotation without the
// flag: an application that names a component with "[[=dicxx::named(...)]]" would compile, and be
// wired without the name.
#if !defined(DICXX_NO_REFLECTION) && defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 16
#error "dicxx: this compiler has static reflection (P2996) and was not asked for it: compile with -std=c++26 -freflection, or define DICXX_NO_REFLECTION to get the frontend without static reflection, which reads no annotations"
#endif
#if !defined(__GNUC__)
#error "dicxx without static reflection reads the names of types and enumerators from __PRETTY_FUNCTION__, which this compiler does not have: it needs Clang or GCC"
#endif
#if !defined(__cpp_structured_bindings) || __cpp_structured_bindings < 202411L
#error "dicxx without static reflection needs structured bindings that introduce a pack (P1061): -std=c++26 with Clang 23 or GCC 16, or later"
#endif
#if !defined(__cpp_static_assert) || __cpp_static_assert < 202306L
#error "dicxx without static reflection needs static_assert messages that are computed (P2741): -std=c++26 with Clang 23 or GCC 16, or later"
#endif
#if !defined(__cpp_if_consteval) || __cpp_if_consteval < 202106L
#error "dicxx needs 'if consteval' (P1938)"
#endif

#endif
