// Probe: P2741R3, user-generated static_assert messages. The message is computed during constant
// evaluation and moved to static storage (P3491R3). With -DDICXX_PROBE_FAIL the assertion fails
// and the compiler must print the computed text; the build checks that as a second test.
#include <meta>
#include <string>
#include <string_view>
#include <vector>

#if !defined(__cpp_static_assert) || __cpp_static_assert < 202306L
#error "the compiler does not announce P2741 user-generated static_assert messages"
#endif

namespace probe {

struct Verdict {
    bool ok;
    std::string_view message;
};

consteval Verdict verify(int bound_keys, int needed_keys) {
    std::string report;
    for (int key = bound_keys; key < needed_keys; ++key) {
        report += "missing binding: key";
        report += static_cast<char>('0' + key);
        report += "; ";
    }
    return Verdict{report.empty(), std::string_view(std::define_static_string(report), report.size())};
}

inline constexpr Verdict complete = verify(3, 3);
static_assert(complete.ok, complete.message);

inline constexpr Verdict broken = verify(1, 3);
static_assert(!broken.ok);
static_assert(broken.message == "missing binding: key1; missing binding: key2; ");

#ifdef DICXX_PROBE_FAIL
static_assert(broken.ok, broken.message);
#endif

}  // namespace probe

int main() { return 0; }
