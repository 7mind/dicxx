// The version of the library, and the check that the compiler provides what it is built on.
#pragma once

#include <version>

#define DICXX_VERSION_MAJOR 0
#define DICXX_VERSION_MINOR 1
#define DICXX_VERSION_PATCH 0

#if !defined(__cpp_impl_reflection) || __cpp_impl_reflection < 202506L
#error "dicxx needs C++26 static reflection (P2996): GCC 16 or later with -std=c++26 -freflection"
#endif
#if !defined(__cpp_exceptions)
#error "dicxx needs exceptions: it cannot be built with -fno-exceptions"
#endif
#if !defined(__cpp_constexpr_exceptions) || __cpp_constexpr_exceptions < 202411L
#error "dicxx needs exceptions during constant evaluation (P3068)"
#endif
#if !defined(__cpp_lib_define_static) || __cpp_lib_define_static < 202506L
#error "dicxx needs std::define_static_string and std::define_static_array (P3491)"
#endif
