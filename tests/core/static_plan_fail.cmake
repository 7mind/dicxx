# the compiler prints the planning error of a static plan that could not be made
dicxx_add_compile_failure_test(
    NAME static_plan.failure.header
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_plan_failure.cpp
    EXPECT "static assertion failed: planning failed under the activation Mode:test: 1 issue")
dicxx_add_compile_failure_test(
    NAME static_plan.failure.issue
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_plan_failure.cpp
    EXPECT "missing binding: failing::Config")
dicxx_add_compile_failure_test(
    NAME static_plan.failure.path
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_plan_failure.cpp
    EXPECT "path: failing::Server -> failing::Config")
