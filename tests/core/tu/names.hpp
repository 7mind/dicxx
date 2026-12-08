// What the two units of the names test share. Each of them includes names_types.hpp by its own
// path and mentions the cache in its own way before it includes this file.
#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "dicxx/dicxx.hpp"

namespace named {

// copied returns the characters of a text as a value. What a unit keeps of a name in this way is
// an object of that unit alone: the linker makes it one with nothing.
template <std::size_t Size> consteval std::array<char, Size> copied(std::string_view text) {
    std::array<char, Size> out{};
    for (std::size_t i = 0; i < Size; ++i) {
        out[i] = text[i];
    }
    return out;
}

// What a unit says about a type, each in its own code.
struct Said {
    // the name as this unit prints it
    std::string printed;
    // the name as the code of this unit reads it when the program runs
    std::string read;
    // the name of the type when the program runs
    std::string name;
    // what a provider that this unit made says of itself: the name is in it
    std::string described;
    // the plan of a module that this unit planned: the provider is in it
    std::string plan;
};

}  // namespace named

// defined in names_first.cpp, which leaves the default argument out
namespace names_first {
named::Said cache();
named::Said closure();
}  // namespace names_first

// defined in names_second.cpp, which writes the default argument out
namespace names_second {
named::Said cache();
named::Said closure();
}  // namespace names_second
