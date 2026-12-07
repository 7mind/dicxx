// A text that leaves constant evaluation.
#pragma once

#include <meta>
#include <string>
#include <string_view>

namespace static_text {

// stored moves a text that was computed during constant evaluation to static storage. The message
// of a static assertion is read character by character: a text in static storage is computed once,
// and not once more for every character.
consteval std::string_view stored(const std::string& text) {
    return std::string_view(std::define_static_string(text), text.size());
}

}  // namespace static_text
