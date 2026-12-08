// The text of a list of values in the messages of the ported tests: what std::format gives for a
// std::vector (P2286), "[1, 2, 3]", and "1, 2, 3" for the format "n", with the texts in quotes.
//
// The standard libraries of GCC 13 and 14 do not format a range. With them a std::vector is
// formatted by what stands here: the formatter at the end, which is absent where the standard
// library has its own, calls listed. listed itself is there with every standard library, so that
// its test runs with each of them, and compares it with std::format where that formats a range.
#pragma once

#include <algorithm>
#include <concepts>
#include <format>
#include <string>
#include <string_view>
#include <vector>
#include <version>

namespace reporting {

template <class T> inline constexpr bool is_vector = false;
template <class T, class Allocator> inline constexpr bool is_vector<std::vector<T, Allocator>> = true;

// formatted_as_text tells whether std::format writes a value as a text: a text itself, and a value
// whose formatter is derived from that of a text, as those of the values of the solver are. As
// an element of a range std::format writes such a value in quotes.
template <class T>
concept formatted_as_text = std::convertible_to<const T&, std::string_view> ||
                            std::derived_from<std::formatter<T>, std::formatter<std::string>> ||
                            std::derived_from<std::formatter<T>, std::formatter<std::string_view>>;

// in_quotes renders a text as an element of a list: between double quotes, with a backslash
// before a quote and a backslash, and with the names of a tab, a line feed and a carriage return.
inline std::string in_quotes(std::string_view text) {
    std::string out = "\"";
    for (const char character : text) {
        switch (character) {
        case '\t':
            out += "\\t";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        default:
            out += character;
        }
    }
    out += '"';
    return out;
}

template <class T, class Allocator> std::string listed(const std::vector<T, Allocator>& values, bool brackets);

// listed_value renders one value of a list: a list in brackets, what is formatted as a text in
// quotes, and anything else as std::format does.
template <class T> std::string listed_value(const T& value) {
    if constexpr (is_vector<T>) {
        return listed(value, true);
    } else if constexpr (formatted_as_text<T>) {
        return in_quotes(std::format("{}", value));
    } else {
        return std::format("{}", value);
    }
}

// listed renders the values of a list with ", " between them, in square brackets unless it is
// told otherwise.
template <class T, class Allocator> std::string listed(const std::vector<T, Allocator>& values, bool brackets) {
    std::string out = brackets ? "[" : "";
    bool first = true;
    for (const auto& value : values) {
        out += first ? "" : ", ";
        first = false;
        // the element of a std::vector<bool> is no bool
        if constexpr (std::same_as<T, bool>) {
            out += listed_value(static_cast<bool>(value));
        } else {
            out += listed_value(value);
        }
    }
    out += brackets ? "]" : "";
    return out;
}

}  // namespace reporting

#if !defined(__cpp_lib_format_ranges)

// What std::format does with a std::vector where the standard library has no formatter of ranges.
// Of the formats of a range it knows the empty one and "n", which leaves the brackets out: the
// tests use no other.
template <class T, class Allocator> struct std::formatter<std::vector<T, Allocator>, char> {
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context) {
        auto at = context.begin();
        if (at != context.end() && *at == 'n') {
            brackets_ = false;
            ++at;
        }
        if (at != context.end() && *at != '}') {
            throw std::format_error("a std::vector is formatted with {} or {:n} here, and with nothing else");
        }
        return at;
    }

    template <class Context> auto format(const std::vector<T, Allocator>& values, Context& context) const {
        const std::string text = reporting::listed(values, brackets_);
        return std::copy(text.begin(), text.end(), context.out());
    }

  private:
    bool brackets_ = true;
};

#endif
