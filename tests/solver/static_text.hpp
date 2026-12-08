// A text, and a sequence of values, that leave constant evaluation.
//
// With std::define_static_string and std::define_static_array (P3491) a value that was computed
// is moved to static storage. Where the library does without them (DICXX_DEFINE_STATIC is 0: a
// compiler without static reflection, or DICXX_NO_REFLECTION) the tests do too: the function that
// computes the value is a template argument, and a variable template holds what it returns.
#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "dicxx/detail/config.hpp"

#if DICXX_DEFINE_STATIC
#include <meta>
#endif

namespace static_text {

#if DICXX_DEFINE_STATIC

// stored moves a text that was computed during constant evaluation to static storage. GCC 16.2
// reads the message of a static assertion character by character, and evaluates a message that is
// an expression returning a std::string once more for every character: the time to report a
// failure grows with the length of the report. A text in static storage is computed once.
consteval std::string_view stored(const std::string& text) {
    return std::string_view(std::define_static_string(text), text.size());
}

#else

// text_capacity is the number of characters of a text that kept holds; a longer one is cut and
// ends with cut_mark.
inline constexpr std::size_t text_capacity = 4096;
inline constexpr std::string_view cut_mark = " [...]";

// Text is a text of at most Capacity characters as a value.
template <std::size_t Capacity> struct Text {
    std::array<char, Capacity + 1> characters{};
    std::size_t size = 0;
};

// The function is called once, into a buffer of fixed capacity: what it computes may be costly,
// and a constant evaluation cannot keep a std::string. A second object has the size that the
// first one found.
template <auto Make> consteval Text<text_capacity> computed() {
    const std::string text = Make();
    Text<text_capacity> out;
    for (char c : text) {
        if (out.size == text_capacity) {
            out.size -= cut_mark.size();
            for (char mark : cut_mark) {
                out.characters[out.size++] = mark;
            }
            break;
        }
        out.characters[out.size++] = c;
    }
    return out;
}
template <auto Make> inline constexpr Text<text_capacity> computed_text = computed<Make>();

template <auto Make> consteval Text<computed_text<Make>.size> trimmed() {
    Text<computed_text<Make>.size> out;
    for (; out.size < computed_text<Make>.size; ++out.size) {
        out.characters[out.size] = computed_text<Make>.characters[out.size];
    }
    return out;
}
template <auto Make> inline constexpr Text<computed_text<Make>.size> kept_text = trimmed<Make>();

// kept returns the text that the function Make computes, in static storage: the function is
// evaluated once, by the compiler.
template <auto Make> consteval std::string_view kept() {
    return std::string_view(kept_text<Make>.characters.data(), kept_text<Make>.size);
}

// kept_values does the same for a sequence of values, which the function returns as a
// std::vector. The function is evaluated twice: for the number of values, and for the values.
template <auto Make> inline constexpr std::size_t value_count = Make().size();

template <auto Make> consteval auto copied() {
    const auto values = Make();
    std::array<typename decltype(values)::value_type, value_count<Make>> out{};
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = values[i];
    }
    return out;
}
template <auto Make> inline constexpr auto kept_array = copied<Make>();

template <auto Make> consteval auto kept_values() {
    return std::span<const typename decltype(kept_array<Make>)::value_type>(kept_array<Make>);
}

#endif

}  // namespace static_text
