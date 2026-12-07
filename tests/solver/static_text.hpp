// A text that leaves constant evaluation.
#pragma once

#include <meta>
#include <string>
#include <string_view>

namespace static_text {

// stored moves a text that was computed during constant evaluation to static storage. GCC 16.2
// reads the message of a static assertion character by character, and evaluates a message that is
// an expression returning a std::string once more for every character: the time to report a
// failure grows with the length of the report. A text in static storage is computed once.
consteval std::string_view stored(const std::string& text) {
    return std::string_view(std::define_static_string(text), text.size());
}

}  // namespace static_text
