// The harness tested with itself: a case runs, its checks are counted, and REQUIRE ends a case.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

static int reached_after_require = 0;

TEST(checks_are_counted) {
    int before = testing::progress().checks;
    CHECK(1 + 1 == 2);
    CHECK_EQ(std::string("a") + "b", "ab");
    int after = testing::progress().checks;
    CHECK_EQ(after, before + 2);
}

TEST(require_ends_the_case) {
    // a REQUIRE that holds lets the case go on
    REQUIRE(true);
    ++reached_after_require;
    CHECK_EQ(reached_after_require, 1);
}
