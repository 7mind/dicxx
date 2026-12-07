# A static_assert on the report of verify_static fails the compilation of a program whose module
# has a missing binding, and the compiler prints the report. The line in the report is the line of
# the binding of app::DB in fail/static_verify_missing.cpp.
dicxx_add_compile_failure_test(
    NAME core.static_verify.missing_binding
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_missing.cpp
    EXPECT [[static assertion failed: verification failed: 1 failure, 0 unused bindings

missing binding: app::DBConfig
    path: app::Orders -> app::Repository -> app::DB -> app::DBConfig
    needed by:
        make app::DB := app::DB(app::DBConfig) -> app::DB (fail/static_verify_missing.cpp:20)
    under: repo:prod, scene:provided
    counterexample: repo:prod, scene:provided, world:real]])

# the control: with the combination of the hole forbidden, the same file compiles
dicxx_add_test(test_core_static_verify_control ${CMAKE_CURRENT_LIST_DIR}/fail/static_verify_missing.cpp)
target_compile_definitions(test_core_static_verify_control PRIVATE STATIC_VERIFY_FORBIDS_THE_HOLE)
