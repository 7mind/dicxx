// Probe: what the standard library of the build has of the facilities that the library uses and
// that not every standard library has, and what it does differently. The program prints it, and
// the build checks it against the standard library.
//
// The standard library of LLVM 23 (libc++) has no std::move_only_function (P0288), and has
// std::osyncstream (P0053) only when the compiler is given -fexperimental-library: its
// feature-test macros say so, and they are what dicxx/detail/config.hpp goes by. The standard
// libraries of GCC 13 to 16 have both.
//
// The library itself uses neither std::format of a range (P2286) nor std::print (P2093). Its
// tests format lists in their messages, and two example programs print with std::println: the
// standard library of GCC 13 has neither, and that of GCC 14 does not format a range.
//
// Two more things differ that no macro announces. The standard library of LLVM declares the call
// of std::default_delete noexcept, which the standard permits and that of GCC does not do: what
// the destructor of an object throws ends the program there when a std::unique_ptr deletes the
// object (dicxx/binding.hpp). And it tells Clang by which name a specialisation of one of its
// templates goes, so Clang prints std::ostream where it prints std::basic_ostream<char> with the
// standard library of GCC, as GCC does (dicxx/detail/printed.hpp).
#include <cstdio>
#include <memory>
#include <ostream>
#include <version>

namespace probe::signatures {

// the signature of this function spells T
template <class T> constexpr const char* signature() noexcept { return __PRETTY_FUNCTION__; }

}  // namespace probe::signatures

namespace {

struct Component {};

void show(const char* what, long value) {
    if (value == 0) {
        std::printf("%s: none\n", what);
    } else {
        std::printf("%s: %ld\n", what, value);
    }
}

}  // namespace

int main() {
#if defined(_LIBCPP_VERSION)
    std::printf("standard library: LLVM %d\n", _LIBCPP_VERSION);
#elif defined(_GLIBCXX_RELEASE)
    std::printf("standard library: GCC %d\n", _GLIBCXX_RELEASE);
#else
    std::printf("standard library: another one\n");
#endif
#if defined(__cpp_lib_move_only_function)
    show("std::move_only_function (P0288)", __cpp_lib_move_only_function);
#else
    show("std::move_only_function (P0288)", 0);
#endif
#if defined(__cpp_lib_syncbuf)
    show("std::osyncstream (P0053)", __cpp_lib_syncbuf);
#else
    show("std::osyncstream (P0053)", 0);
#endif
#if defined(__cpp_lib_format_ranges)
    show("std::format of a range (P2286)", __cpp_lib_format_ranges);
#else
    show("std::format of a range (P2286)", 0);
#endif
#if defined(__cpp_lib_print)
    show("std::print (P2093)", __cpp_lib_print);
#else
    show("std::print (P2093)", 0);
#endif
    const bool deleter_must_not_throw = noexcept(std::default_delete<Component>()(static_cast<Component*>(nullptr)));
    std::printf("the call of std::default_delete is declared noexcept: %s\n", deleter_must_not_throw ? "yes" : "no");
    std::printf("the signature of a function for std::ostream: [%s]\n", probe::signatures::signature<std::ostream>());
    return 0;
}
