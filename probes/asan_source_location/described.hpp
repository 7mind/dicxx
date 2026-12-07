// Probe: a std::source_location inside an inline variable template, in two translation units,
// with -fsanitize=address. GCC 16.2 compiles both units and the linker refuses the program:
// "defined in discarded section". Without the sanitizer, and with the place kept as plain data
// (file, line, column), it links. The build runs the two links and checks both answers; when the
// first one starts to succeed, dicxx::Position is no longer needed for this reason.
#pragma once

#include <cstdint>
#include <source_location>

namespace probe {

struct Described {
    const char* name;
#ifdef PROBE_PLAIN_DATA
    const char* file;
    std::uint_least32_t line;
#else
    std::source_location where;
#endif
};

#ifdef PROBE_PLAIN_DATA
template <class T> inline constexpr Described described{"x", __FILE__, __LINE__};
#else
template <class T> inline constexpr Described described{"x", std::source_location::current()};
#endif

const Described* one();
const Described* two();

}  // namespace probe
