# One program per language facility that the library relies on. A probe that does not compile or
# does not exit with 0 says which facility the compiler lacks; the list is in
# docs/upstream-reference.md.
set(DICXX_PROBES
    basic_reflection
    function_parameters
    constructors
    annotations
    expansion_statements
    static_storage
    constant_evaluation
    static_assert_message
)

foreach(probe IN LISTS DICXX_PROBES)
    add_executable(probe_${probe} ${probe}.cpp)
    target_link_libraries(probe_${probe} PRIVATE dicxx::dicxx dicxx_warnings)
    add_test(NAME probe.${probe} COMMAND probe_${probe})
endforeach()

# the failing assertion must show the text that was computed at compile time
dicxx_add_compile_failure_test(
    NAME probe.static_assert_message.text
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/static_assert_message.cpp
    DEFINITIONS DICXX_PROBE_FAIL
    EXPECT "static assertion failed: missing binding: key1; missing binding: key2; "
)
