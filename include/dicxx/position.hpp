// Position: a place in a source file.
#pragma once

#include <cstdint>
#include <source_location>

namespace dicxx {

// Position says where a binding was defined or an enumeration declared: what a
// std::source_location says, as plain data. A std::source_location converts to it.
//
// It exists because of where such places are kept. The description of an axis is one static object
// per enumeration, and GCC 16.2 does not link a program in which two translation units have an
// inline variable template that holds a std::source_location when it is built with
// -fsanitize=address (probes/asan_source_location).
class Position {
  public:
    constexpr Position() noexcept = default;
    constexpr Position(const std::source_location& where) noexcept
        : file_(where.file_name()), line_(where.line()), column_(where.column()) {}
    // file must outlive the Position: a text in static storage.
    constexpr Position(const char* file, std::uint_least32_t line, std::uint_least32_t column) noexcept
        : file_(file), line_(line), column_(column) {}

    constexpr const char* file_name() const noexcept { return file_; }
    constexpr std::uint_least32_t line() const noexcept { return line_; }
    constexpr std::uint_least32_t column() const noexcept { return column_; }

  private:
    const char* file_ = "";
    std::uint_least32_t line_ = 0;
    std::uint_least32_t column_ = 0;
};

}  // namespace dicxx
