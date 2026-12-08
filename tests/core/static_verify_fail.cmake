# A static_assert on the report of verify_static fails the compilation of a program whose module
# has a missing binding, and the compiler prints the report. The line in the report is the line of
# the binding of app::DB in fail/static_verify_missing.cpp.
dicxx_failed_assertion(dicxx_failed_wiring "wiring.ok")
dicxx_add_compile_failure_test(
    NAME core.static_verify.missing_binding
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_missing.cpp
    EXPECT "${dicxx_failed_wiring}verification failed: 1 failure, 0 unused bindings

missing binding: app::DBConfig
    path: app::Orders -> app::Repository -> app::DB -> app::DBConfig
    needed by:
        make app::DB := app::DB(app::DBConfig) -> app::DB (fail/static_verify_missing.cpp:20)
    under: repo:prod, scene:provided
    counterexample: repo:prod, scene:provided, world:real")

# the control: with the combination of the hole forbidden, the same file compiles
dicxx_add_test(test_core_static_verify_control ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_missing.cpp)
target_compile_definitions(test_core_static_verify_control PRIVATE STATIC_VERIFY_FORBIDS_THE_HOLE)

# A verification that proved nothing is not a success: the compilation stops when the budget of
# pairs or the budget of the search ran out, and when the exclusions forbid every activation.
dicxx_failed_assertion(dicxx_failed_report "report.ok")
dicxx_add_compile_failure_test(
    NAME core.static_verify.budget_exhausted
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_bounds.cpp
    DEFINITIONS BOUNDS_BUDGET
    EXPECT "${dicxx_failed_report}verification is incomplete: the budget was exhausted after 1 pairs")
dicxx_add_compile_failure_test(
    NAME core.static_verify.search_budget_exhausted
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_bounds.cpp
    DEFINITIONS BOUNDS_SEARCH_BUDGET
    EXPECT "${dicxx_failed_report}verification is incomplete: the search for an activation that the exclusions permit exhausted its budget")
dicxx_add_compile_failure_test(
    NAME core.static_verify.vacuous
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_bounds.cpp
    DEFINITIONS BOUNDS_VACUOUS
    EXPECT "${dicxx_failed_report}verification is vacuous: the exclusions forbid every activation")
dicxx_add_test(test_core_static_verify_bounds_control ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_bounds.cpp)
