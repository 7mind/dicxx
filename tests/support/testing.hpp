// A test harness of one header: TEST registers a case, CHECK records a failure and goes on,
// REQUIRE ends the case. A test program is one or more translation units that include this header
// and one that defines DICXX_TEST_MAIN before it.
//
// The program runs every case, or those whose name contains the first argument.
#pragma once

#include <cstdio>
#include <exception>
#include <format>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

namespace testing {

struct Case {
    const char* name;
    void (*run)();
};

// the cases of the program, in the order of their registration
inline std::vector<Case>& cases() {
    static std::vector<Case> all;
    return all;
}

struct Registration {
    Registration(const char* name, void (*run)()) { cases().push_back(Case{name, run}); }
};

// thrown by REQUIRE to end a case
struct Abort {};

struct Progress {
    int checks = 0;
    int failures = 0;
};

inline Progress& progress() {
    static Progress p;
    return p;
}

inline void report(std::source_location where, std::string_view what) {
    ++progress().failures;
    std::fprintf(stderr, "    %s:%u: %.*s\n", where.file_name(), static_cast<unsigned>(where.line()),
                 static_cast<int>(what.size()), what.data());
}

template <class T> std::string show(const T& value) {
    if constexpr (std::formattable<T, char>) {
        return std::format("{}", value);
    } else {
        return "<value>";
    }
}

inline bool check(bool ok, std::string_view expression, std::source_location where = std::source_location::current()) {
    ++progress().checks;
    if (!ok) {
        report(where, std::format("CHECK failed: {}", expression));
    }
    return ok;
}

template <class A, class B>
bool check_eq(const A& a, const B& b, std::string_view expression,
              std::source_location where = std::source_location::current()) {
    ++progress().checks;
    bool ok = (a == b);
    if (!ok) {
        report(where, std::format("CHECK_EQ failed: {}\n        left:  {}\n        right: {}", expression, show(a), show(b)));
    }
    return ok;
}

inline int run_all(int argc, char** argv) {
    std::string_view filter = argc > 1 ? argv[1] : "";
    int failed = 0;
    int ran = 0;
    for (const Case& c : cases()) {
        if (std::string_view(c.name).find(filter) == std::string_view::npos) {
            continue;
        }
        ++ran;
        int before = progress().failures;
        std::fprintf(stderr, "[ RUN  ] %s\n", c.name);
        try {
            c.run();
        } catch (const Abort&) {
        } catch (const std::exception& e) {
            report(std::source_location::current(), std::format("unexpected exception: {}", e.what()));
        } catch (...) {
            report(std::source_location::current(), "unexpected exception of an unknown type");
        }
        if (progress().failures != before) {
            ++failed;
            std::fprintf(stderr, "[ FAIL ] %s\n", c.name);
        }
    }
    std::fprintf(stderr, "%d cases, %d failed, %d checks\n", ran, failed, progress().checks);
    if (ran == 0) {
        std::fprintf(stderr, "no case matches '%.*s'\n", static_cast<int>(filter.size()), filter.data());
        return 2;
    }
    return failed == 0 ? 0 : 1;
}

}  // namespace testing

#define DICXX_TEST_CONCAT2(a, b) a##b
#define DICXX_TEST_CONCAT(a, b) DICXX_TEST_CONCAT2(a, b)

#define TEST(name)                                                                               \
    static void name();                                                                          \
    static const ::testing::Registration DICXX_TEST_CONCAT(name, _registration){#name, &name};   \
    static void name()

#define CHECK(condition) ::testing::check(static_cast<bool>(condition), #condition)
#define CHECK_EQ(a, b) ::testing::check_eq((a), (b), #a " == " #b)
#define REQUIRE(condition)                                               \
    do {                                                                 \
        if (!::testing::check(static_cast<bool>(condition), #condition)) \
            throw ::testing::Abort{};                                    \
    } while (false)
#define REQUIRE_EQ(a, b)                                    \
    do {                                                    \
        if (!::testing::check_eq((a), (b), #a " == " #b))   \
            throw ::testing::Abort{};                       \
    } while (false)

#ifdef DICXX_TEST_MAIN
int main(int argc, char** argv) { return ::testing::run_all(argc, argv); }
#endif
