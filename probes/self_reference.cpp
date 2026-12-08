// Probe: an object that points into itself as a constant.
//
// Without std::define_static_string the text of a report that the compiler computed has to be
// kept in the report. The report could then hand it out as a std::string_view to its own
// characters, as it does with static storage, if a constexpr function could return such an object
// into a constexpr variable.
//
// Both compilers accept a constexpr variable that its own constructor makes point into itself.
// When a function returns the object (PROBE_RETURNED), Clang 23 constructs it in the variable and
// accepts it. GCC 16.2 does not let the view be read: "the value of 'report' is not usable in a
// constant expression", "'report' used in its own initializer". So a StaticReport of the frontend
// without static reflection has a message that is a text of its own and no view (dicxx/verify.hpp).
#include <string_view>

struct Report {
    char characters[4]{'a', 'b', 'c', '\0'};
    std::string_view message;

    constexpr Report() { message = std::string_view(characters, 3); }
};

#if defined(PROBE_RETURNED)
constexpr Report make() { return Report(); }
constexpr Report report = make();
#else
constexpr Report report;
#endif

static_assert(report.message == "abc");
static_assert(report.message.data() == report.characters);

int main() { return report.message.size() == 3 ? 0 : 1; }
