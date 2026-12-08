// Found by review: a type that two translation units print differently had two hashes, one folded
// into the code of each unit. A component that one unit made was not found by the other, and a
// plan that the compiler made in one unit was refused by the other as made from another module.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstdio>

#include "core/tu/spelled_app.hpp"

TEST(a_type_that_two_units_print_differently_is_one_type) {
    const spelled::Said in_short = spelled_short::said();
    const spelled::Said in_long = spelled_long::said();
    // the premise: without it the test shows nothing, and says so
    if (in_short.name == in_long.name) {
        std::fprintf(stderr, "    note: both units print %s; the compiler no longer prints what a unit wrote\n",
                     in_short.name.c_str());
    }
    CHECK_EQ(in_short.hash, in_long.hash);
    CHECK_EQ(in_short.key_hash, in_long.key_hash);
}

TEST(a_component_that_one_unit_made_is_found_by_the_other) {
    const dicxx::Locator made_in_short = spelled_short::produce();
    const dicxx::Locator made_in_long = spelled_long::produce();
    CHECK(spelled_short::finds(made_in_short));
    CHECK(spelled_long::finds(made_in_short));
    CHECK(spelled_short::finds(made_in_long));
    CHECK(spelled_long::finds(made_in_long));
}

#if DICXX_DEFINE_STATIC
TEST(a_plan_that_the_compiler_made_in_one_unit_is_joined_in_the_other) {
    CHECK_EQ(spelled_short::thaws(spelled_short::static_plan()), "");
    CHECK_EQ(spelled_long::thaws(spelled_short::static_plan()), "");
    CHECK_EQ(spelled_short::thaws(spelled_long::static_plan()), "");
    CHECK_EQ(spelled_long::thaws(spelled_long::static_plan()), "");
}
#endif
