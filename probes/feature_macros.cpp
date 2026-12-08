// Probe: the feature-test macros that decide which frontend of the library a compiler gets, and
// what the frontend without static reflection needs. The program prints what the compiler
// announces with the flags of the build, and the build checks it against the compiler.
//
// Clang 23 accepts -freflection, with a warning that the argument is unused, and announces no
// reflection with it: the macro __cpp_impl_reflection is what tells, not the flag. GCC 16
// announces reflection with the flag and not without. Clang announces no exceptions during constant
// evaluation either (P3068), and the standard library of GCC then has no
// std::define_static_string (P3491), which is declared in <meta>.
#include <cstdio>
#include <version>

namespace {

void show(const char* what, long value) {
    if (value == 0) {
        std::printf("%s: none\n", what);
    } else {
        std::printf("%s: %ld\n", what, value);
    }
}

}  // namespace

int main() {
#if defined(__cpp_impl_reflection)
    show("static reflection (P2996)", __cpp_impl_reflection);
#else
    show("static reflection (P2996)", 0);
#endif
#if defined(__cpp_lib_define_static)
    show("define_static_string (P3491)", __cpp_lib_define_static);
#else
    show("define_static_string (P3491)", 0);
#endif
#if defined(__cpp_constexpr_exceptions)
    show("exceptions during constant evaluation (P3068)", __cpp_constexpr_exceptions);
#else
    show("exceptions during constant evaluation (P3068)", 0);
#endif
#if defined(__cpp_structured_bindings)
    show("structured bindings, with packs from 202411 (P1061)", __cpp_structured_bindings);
#else
    show("structured bindings, with packs from 202411 (P1061)", 0);
#endif
#if defined(__cpp_static_assert)
    show("static_assert, with computed messages from 202306 (P2741)", __cpp_static_assert);
#else
    show("static_assert, with computed messages from 202306 (P2741)", 0);
#endif
#if defined(__cpp_if_consteval)
    show("if consteval (P1938)", __cpp_if_consteval);
#else
    show("if consteval (P1938)", 0);
#endif
#if defined(__cpp_deleted_function)
    show("a deleted function with a reason (P2573)", __cpp_deleted_function);
#else
    show("a deleted function with a reason (P2573)", 0);
#endif
    return 0;
}
