// A defect of GCC 16.2 that the library works around (dicxx/detail/printed.hpp): the length of a
// text is asked for that begins in the middle of an array of characters which a constant
// evaluation filled. The array ends with a null character, the program computes the right
// length, and the compiler warns all the same that the text has no end, when it optimises.
//
// With PROBE_FROM_THE_START the text begins where the array begins, and the compiler is content:
// which is why the library copies an identifier out of the name it stands in.
#include <cstddef>
#include <cstdio>
#include <string_view>

struct Text {
    char characters[8]{};
};

constexpr Text spell() {
    Text out{};
    const char* from = "abcdefg";
    for (std::size_t i = 0; i < 7; ++i) {
        out.characters[i] = from[i];
    }
    return out;
}

inline constexpr Text text = spell();

#if defined(PROBE_FROM_THE_START)
constexpr const char* part() { return text.characters; }
constexpr std::size_t expected = 7;
#else
constexpr const char* part() { return text.characters + 3; }
constexpr std::size_t expected = 4;
#endif

int main() {
    // the length is found by the constructor: strlen
    const std::string_view view(part());
    std::printf("the length of the text: %zu\n", view.size());
    return view.size() == expected ? 0 : 1;
}
