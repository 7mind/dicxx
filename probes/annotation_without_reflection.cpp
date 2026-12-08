// An annotation, "[[=expression]]" (P3394), with a compiler that was not asked for static
// reflection, or that has none.
//
// GCC 16.2 without -freflection accepts an annotation, with every warning enabled, and looks at
// its expression: a name that is not declared and a function that is deleted are errors there as
// anywhere else. What it does not do is keep the annotation: nothing can ask for it without
// reflection. So a library cannot tell that an annotation was written and went unread, and it can
// make one that it would not read a compile error by what the expression names.
//
// Clang 23 does not know the syntax: an annotation is a syntax error there.
//
// Without a macro the file has two annotations whose expressions are constants. PROBE_DELETED
// names a deleted function in an annotation, PROBE_UNDECLARED a name that is not declared.
#include <cstdio>

namespace probe {

struct Named {
    const char* text;
};
constexpr Named named(const char* text) { return Named{text}; }
struct Marked {};
inline constexpr Marked marked{};

void unread() = delete("an annotation that nothing reads");

struct Database {};

struct Replication {
#if defined(PROBE_DELETED)
    Replication(Database& primary, [[=unread]] Database& replica);
#elif defined(PROBE_UNDECLARED)
    Replication(Database& primary, [[=not_declared_anywhere("replica")]] Database& replica);
#else
    Replication(Database& primary, [[=named("replica")]] Database& replica);
#endif
};

enum class [[=named("repo")]] Repo { prod, dummy, count [[=marked]] };

}  // namespace probe

int main() {
    std::printf("an annotation was accepted\n");
    return 0;
}
