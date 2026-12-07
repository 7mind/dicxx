// Text helpers of the command-line parser and of the role launcher. They work during constant
// evaluation, where std::format is not available.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "dicxx/detail/text.hpp"

namespace dicxx::cli::detail {

// text and join are those of the library: they copy and concatenate characters in the way that
// constant evaluation accepts under every set of flags; see dicxx/detail/text.hpp.
using dicxx::detail::join;
using dicxx::detail::text;

// continuation_bytes tells how many bytes follow the first byte of a UTF-8 sequence of several
// bytes; 0 for a byte that starts none.
constexpr std::size_t continuation_bytes(unsigned char first) {
    constexpr unsigned char two_bytes = 0xC0;
    constexpr unsigned char three_bytes = 0xE0;
    constexpr unsigned char four_bytes = 0xF0;
    constexpr unsigned char beyond = 0xF8;
    if (first < two_bytes || first >= beyond) {
        return 0;
    }
    return first < three_bytes ? 1 : (first < four_bytes ? 2 : 3);
}

// quote renders a text between double quotes, as Go's %q does: a quote and a backslash are
// escaped, control characters are written as \n, \t and the like or as \x with two hexadecimal
// digits. Text beyond ASCII is kept as it is when it is well-formed UTF-8; a byte that is not part
// of such a sequence is written as \x too.
constexpr std::string quote(std::string_view value) {
    constexpr std::string_view digits = "0123456789abcdef";
    constexpr int bits_of_a_digit = 4;
    constexpr unsigned char low_digit = 0x0F;
    constexpr unsigned char first_printable = 0x20;
    constexpr unsigned char delete_character = 0x7F;
    constexpr unsigned char first_beyond_ascii = 0x80;
    constexpr unsigned char continuation_mask = 0xC0;
    constexpr unsigned char continuation_mark = 0x80;
    std::string out = "\"";
    auto escape_byte = [&](unsigned char byte) {
        out += "\\x";
        out += digits[byte >> bits_of_a_digit];
        out += digits[byte & low_digit];
    };
    for (std::size_t i = 0; i < value.size(); ++i) {
        const unsigned char byte = static_cast<unsigned char>(value[i]);
        switch (byte) {
        case '"':
            out += "\\\"";
            continue;
        case '\\':
            out += "\\\\";
            continue;
        case '\a':
            out += "\\a";
            continue;
        case '\b':
            out += "\\b";
            continue;
        case '\f':
            out += "\\f";
            continue;
        case '\n':
            out += "\\n";
            continue;
        case '\r':
            out += "\\r";
            continue;
        case '\t':
            out += "\\t";
            continue;
        case '\v':
            out += "\\v";
            continue;
        default:
            break;
        }
        if (byte < first_printable || byte == delete_character) {
            escape_byte(byte);
        } else if (byte < first_beyond_ascii) {
            out += static_cast<char>(byte);
        } else {
            const std::size_t more = continuation_bytes(byte);
            bool well_formed = more > 0 && i + more < value.size();
            for (std::size_t k = 1; well_formed && k <= more; ++k) {
                well_formed = (static_cast<unsigned char>(value[i + k]) & continuation_mask) == continuation_mark;
            }
            if (!well_formed) {
                escape_byte(byte);
                continue;
            }
            out += text(value.substr(i, more + 1));
            i += more;
        }
    }
    out += '"';
    return out;
}

}  // namespace dicxx::cli::detail
