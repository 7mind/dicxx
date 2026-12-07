# One program per language facility that the library relies on. A probe that does not compile or
# does not exit with 0 says which facility the compiler lacks; the list is in
# docs/upstream-reference.md.
set(DICXX_PROBES
    basic_reflection
    function_parameters
    constructors
    annotations
    parameter_annotations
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

# What GCC accepts about addresses of static objects depends on -fsanitize=undefined; the library
# is written for the stricter answer. When this test fails the compiler has changed its mind.
add_executable(probe_static_addresses static_addresses.cpp)
target_link_libraries(probe_static_addresses PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME probe.static_addresses COMMAND probe_static_addresses)
if(DICXX_SANITIZE)
    set(dicxx_addresses_compare "no")
else()
    set(dicxx_addresses_compare "yes")
endif()
set_tests_properties(probe.static_addresses PROPERTIES PASS_REGULAR_EXPRESSION
    "compare during constant evaluation: ${dicxx_addresses_compare}\n.*not to be null during constant evaluation: ${dicxx_addresses_compare}")

# the failing assertion must show the text that was computed at compile time
dicxx_add_compile_failure_test(
    NAME probe.static_assert_message.text
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/static_assert_message.cpp
    DEFINITIONS DICXX_PROBE_FAIL
    EXPECT "static assertion failed: missing binding: key1; missing binding: key2; "
)
