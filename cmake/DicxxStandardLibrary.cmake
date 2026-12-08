# Which standard library the compiler of the build uses.
#
# A consumer of the library does not need to know: the headers go by what the standard library
# announces (include/dicxx/detail/config.hpp). The tests ask, because Clang names some types of
# the standard library of LLVM otherwise than those of GCC's, because the probes say what each
# standard library has, and because two example programs need what an old one lacks.

# dicxx_standard_library_check(<variable> <condition>): whether the preprocessor of the compiler
# finds the condition true once the standard library has said what it is.
function(dicxx_standard_library_check variable condition)
    dicxx_check_cxx26(${variable} "" "
#include <version>
#if !(${condition})
#error \"not this standard library\"
#endif
int main() { return 0; }
")
endfunction()

# the standard library of LLVM (libc++)
dicxx_standard_library_check(DICXX_STANDARD_LIBRARY_IS_LIBCXX "defined(_LIBCPP_VERSION)")
# the standard library of a release of GCC (libstdc++) before 14, and before 15
dicxx_standard_library_check(DICXX_STANDARD_LIBRARY_BEFORE_GCC_14 "defined(_GLIBCXX_RELEASE) && _GLIBCXX_RELEASE < 14")
dicxx_standard_library_check(DICXX_STANDARD_LIBRARY_BEFORE_GCC_15 "defined(_GLIBCXX_RELEASE) && _GLIBCXX_RELEASE < 15")
# std::print and std::println (P2093), with which the quickstart and the shop print
dicxx_standard_library_check(DICXX_STANDARD_LIBRARY_HAS_PRINT "defined(__cpp_lib_print)")

# dicxx_experimental_library(<target>): builds the target with what the standard library of LLVM
# calls experimental, which is where it has std::osyncstream. With another standard library the
# function does nothing.
function(dicxx_experimental_library target)
    if(DICXX_STANDARD_LIBRARY_IS_LIBCXX)
        target_compile_options(${target} PRIVATE -fexperimental-library)
        target_link_options(${target} PRIVATE -fexperimental-library)
    endif()
endfunction()
