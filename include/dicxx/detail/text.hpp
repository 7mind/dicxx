// Text helpers that work during constant evaluation, where std::format and std::to_string are not
// available.
#pragma once

#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>

namespace dicxx::detail {

// decimal renders an integer.
template <std::integral T> constexpr std::string decimal(T value) {
    if (value == 0) {
        return "0";
    }
    using Wide = std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>;
    Wide v = static_cast<Wide>(value);
    bool negative = v < 0;
    std::uint64_t magnitude = negative ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
    char buffer[24];
    int at = 24;
    while (magnitude != 0) {
        buffer[--at] = static_cast<char>('0' + magnitude % 10);
        magnitude /= 10;
    }
    if (negative) {
        buffer[--at] = '-';
    }
    return std::string(buffer + at, buffer + 24);
}

// join concatenates the parts with a separator between them.
template <class Range> constexpr std::string join(const Range& parts, std::string_view separator) {
    std::string out;
    bool first = true;
    for (const auto& part : parts) {
        if (!first) {
            out += separator;
        }
        first = false;
        out += part;
    }
    return out;
}

}  // namespace dicxx::detail
