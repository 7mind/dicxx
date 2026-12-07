// The negative control of the harness: a failed CHECK must make the program fail. The build runs
// this program and expects a non-zero exit status.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

TEST(a_failed_check_fails_the_program) { CHECK(1 + 1 == 3); }
