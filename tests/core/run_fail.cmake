# what Injector::run refuses at compile time, in the words of the library
dicxx_add_compile_failure_test(
    NAME run.misuse.returns_a_reference
    SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/run_misuse.cpp
    DEFINITIONS MISUSE_RUN_RETURNS_A_REFERENCE
    EXPECT "a function that is run with components returns nothing or a value that can be moved")

add_executable(run_misuse_control ${CMAKE_CURRENT_LIST_DIR}/fail/run_misuse.cpp)
target_compile_definitions(run_misuse_control PRIVATE MISUSE_NONE)
target_link_libraries(run_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME run.misuse.control COMMAND run_misuse_control)
