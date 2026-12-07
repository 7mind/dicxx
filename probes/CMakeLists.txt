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

# A defect of the compiler that the library works around (dicxx::Position): with
# -fsanitize=address a std::source_location in an inline variable template does not link in two
# translation units. The first test passes while the defect is there; the second shows that the
# same program links when the place is kept as plain data.
set(dicxx_asan_probe ${CMAKE_CURRENT_SOURCE_DIR}/asan_source_location)
add_test(NAME probe.asan_source_location.defect
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsanitize=address ${dicxx_asan_probe}/one.cpp ${dicxx_asan_probe}/two.cpp
            -o ${CMAKE_CURRENT_BINARY_DIR}/asan_source_location_defect)
set_tests_properties(probe.asan_source_location.defect PROPERTIES PASS_REGULAR_EXPRESSION "defined in discarded section")
add_test(NAME probe.asan_source_location.plain_data
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsanitize=address -DPROBE_PLAIN_DATA ${dicxx_asan_probe}/one.cpp
            ${dicxx_asan_probe}/two.cpp -o ${CMAKE_CURRENT_BINARY_DIR}/asan_source_location_plain)

# Another defect of the compiler that the library avoids: a const local aggregate with a short
# std::string is refused during constant evaluation. The first test passes while the defect is
# there; the second shows the same code accepted without the const.
add_test(NAME probe.const_aggregate_string.defect
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only ${CMAKE_CURRENT_SOURCE_DIR}/const_aggregate_string.cpp)
set_tests_properties(probe.const_aggregate_string.defect PROPERTIES PASS_REGULAR_EXPRESSION "modifying a const object")
add_test(NAME probe.const_aggregate_string.without_const
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only -DPROBE_WITHOUT_CONST
            ${CMAKE_CURRENT_SOURCE_DIR}/const_aggregate_string.cpp)
