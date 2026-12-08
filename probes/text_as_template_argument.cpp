// Probe: a text that is computed during constant evaluation, kept as a template argument.
//
// A value of class type can be a template argument (P0732, P1907), and inside the template the
// parameter names an object in static storage: one for every value, the same wherever that value
// is computed. A text that is such a value can be read by the running program through a pointer,
// and its length is part of it. This is how the frontend without static reflection keeps the
// names of types, where the other frontend has std::define_static_string (P3491).
//
// GCC 16 announces __cpp_nontype_template_args as 201911. Clang 23 announces 201411, and has what
// this program uses.
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace probe {

template <std::size_t Capacity> struct Text {
    char characters[Capacity + 1]{};
    std::size_t size = 0;
    constexpr std::string_view view() const noexcept { return std::string_view(characters, size); }
};

// kept returns the text that it is given, where the compiler keeps it
template <auto Value> consteval std::string_view kept() noexcept { return Value.view(); }

// what a constant evaluation makes: the text twice
template <std::size_t Size> consteval Text<2 * Size> doubled(std::string_view text) {
    Text<2 * Size> out;
    for (std::size_t i = 0; i < 2 * Size; ++i) {
        out.characters[i] = text[i % Size];
    }
    out.size = 2 * Size;
    return out;
}

inline constexpr std::string_view first = kept<doubled<2>("ab")>();
inline constexpr std::string_view again = kept<doubled<2>("ab")>();
inline constexpr std::string_view other = kept<doubled<3>("abc")>();

}  // namespace probe

int main() {
    using namespace probe;
    const auto say = [](bool yes) { return yes ? "yes" : "no"; };
    std::printf("a text that was computed is read when the program runs: [%.*s], of %zu characters\n",
                static_cast<int>(first.size()), first.data(), std::strlen(first.data()));
    std::printf("the same text is the same object: %s\n", say(first.data() == again.data()));
    std::printf("another text is another object: %s\n", say(first.data() != other.data() && other == "abcabc"));
    return first == "abab" && first.data() == again.data() && first.data() != other.data() && other == "abcabc" ? 0 : 1;
}
