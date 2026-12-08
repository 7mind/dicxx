// What the compiler offers, and which of the two frontends of the library it gets.
//
// The library reads the declarations of an application (the parameters of a function, the
// constructor of a class, the enumerators of an enumeration) in one of two ways. With C++26 static
// reflection it reads them as they are declared. Without it, it reads what template argument
// deduction, structured bindings and the printed name of a function give, and the application
// states the rest explicitly; docs/compiler-support.md says what that is.
//
// All translation units of a program must be built with the same frontend, as they must agree on
// every other macro that changes what a header declares.
#pragma once

#include <version>

// DICXX_REFLECTION is 1 when the library reads declarations by static reflection (P2996 with the
// header <meta>), and 0 when it uses the frontend without reflection: with a compiler that has
// none, and on request, when DICXX_NO_REFLECTION is defined before the first header of the
// library. A compiler that has reflection and was not asked for it gets neither: dicxx/version.hpp
// stops there, and says the two ways on.
#if !defined(DICXX_NO_REFLECTION) && defined(__cpp_impl_reflection) && __cpp_impl_reflection >= 202506L && __has_include(<meta>)
#define DICXX_REFLECTION 1
#else
#define DICXX_REFLECTION 0
#endif

// DICXX_CONSTEXPR_EXCEPTIONS is 1 when an exception can be thrown and caught during constant
// evaluation (P3068). The identity of a type during constant evaluation is decided that way where
// it is possible, in both frontends; elsewhere addresses are compared (see dicxx/type_id.hpp).
#if defined(__cpp_constexpr_exceptions) && __cpp_constexpr_exceptions >= 202411L
#define DICXX_CONSTEXPR_EXCEPTIONS 1
#else
#define DICXX_CONSTEXPR_EXCEPTIONS 0
#endif

// DICXX_DEFINE_STATIC is 1 when a text or a table that is computed during constant evaluation
// gets static storage from std::define_static_string and std::define_static_array (P3491). They
// are part of <meta>: the frontend without reflection does not use them, whatever the compiler
// has, so that it is the same code with every compiler.
#if DICXX_REFLECTION && defined(__cpp_lib_define_static) && __cpp_lib_define_static >= 202506L
#define DICXX_DEFINE_STATIC 1
#else
#define DICXX_DEFINE_STATIC 0
#endif

// What the standard library offers. The library was written with the standard library of GCC 16;
// a facility of C++23 or earlier that another standard library lacks has a replacement in the
// library, which is used only where the facility is absent: its feature-test macro tells.

// DICXX_STD_MOVE_ONLY_FUNCTION is 1 when the standard library has std::move_only_function (P0288).
// The standard library of LLVM 23 has none; dicxx/detail/move_only_function.hpp has what stands in.
#if defined(__cpp_lib_move_only_function) && __cpp_lib_move_only_function >= 202110L
#define DICXX_STD_MOVE_ONLY_FUNCTION 1
#else
#define DICXX_STD_MOVE_ONLY_FUNCTION 0
#endif

// DICXX_STD_SYNCBUF is 1 when the library writes through std::osyncstream (P0053): where the
// standard library has it and is not that of LLVM. The standard library of LLVM 23 has
// std::osyncstream with -fexperimental-library only, and that one does not flush a stream when
// the request comes before its text is handed over (probes/synced_flush.cpp): a reader at the
// other end of a pipe would wait for what the library wrote. dicxx/detail/whole_write.hpp has
// what stands in, with and without that flag.
#if defined(__cpp_lib_syncbuf) && __cpp_lib_syncbuf >= 201803L && !defined(_LIBCPP_VERSION)
#define DICXX_STD_SYNCBUF 1
#else
#define DICXX_STD_SYNCBUF 0
#endif
