// Probe: the message of a static assertion as a value with data() and size() (P2741), without
// static storage for the text: the frontend without static reflection gives the compiler the
// message of a failed verification this way.
//
// With PROBE_FAIL the assertion fails, and the two compilers begin what they print differently:
// GCC writes "static assertion failed: " and the text, Clang "static assertion failed due to
// requirement 'report.ok': " and the text. The tests that expect a message of the library take the
// beginning from the compiler (dicxx_failed_assertion in cmake/DicxxTesting.cmake).
#include <cstddef>

struct Text {
    char characters[32]{};
    std::size_t length = 0;

    constexpr const char* data() const noexcept { return characters; }
    constexpr std::size_t size() const noexcept { return length; }
};

struct Report {
    bool ok;
    Text message;
};

constexpr Report check(bool ok) {
    Report report{ok, {}};
    const char* text = "the text that was computed";
    while (text[report.message.length] != '\0') {
        report.message.characters[report.message.length] = text[report.message.length];
        ++report.message.length;
    }
    return report;
}

#if defined(PROBE_FAIL)
constexpr Report report = check(false);
#else
constexpr Report report = check(true);
#endif
static_assert(report.ok, report.message);

int main() { return 0; }
