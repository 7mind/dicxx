// A closure at a position that position/second.hpp repeats exactly: same line, same column.
#pragma once
namespace position {
inline constexpr auto first = [] { return 1; };
}  // namespace position
