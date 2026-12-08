// Probe: a std::string of a number of equal characters, std::string(2, ' '), during constant
// evaluation.
//
// GCC evaluates the constructor with its standard library. Clang 23 evaluates it with the
// standard library of LLVM 23 and with those of GCC 14 to 16, and not with that of GCC 13:
// "undefined function '_M_construct' cannot be used in a constant expression". In that library a
// function of <string>, to_string, uses the constructor before the header defines what the
// constructor calls, and Clang goes by the definitions that it has seen where a function is first
// used (probes/constexpr_template_definition.cpp). Appending the characters to an empty text is
// evaluated by every pair that was tried, so the library and its tests append.
//
// The file compiles where the constructor is evaluated, and with PROBE_APPENDED_ONLY everywhere;
// the build checks which.
#include <cstddef>
#include <string>

constexpr std::size_t appended(std::size_t count) {
    std::string text;
    text.append(count, ' ');
    return text.size();
}
static_assert(appended(2) == 2 && appended(40) == 40);

#if !defined(PROBE_APPENDED_ONLY)
constexpr std::size_t constructed(std::size_t count) { return std::string(count, ' ').size(); }
static_assert(constructed(2) == 2 && constructed(40) == 40);
#endif

int main() { return 0; }
