dicxx_add_test(test_harness support/harness_test.cpp)

# a failing check must fail the program, or no other test means anything
dicxx_add_test(test_harness_failure support/harness_failure_test.cpp)
set_tests_properties(test_harness_failure PROPERTIES WILL_FAIL TRUE)

# under ThreadSanitizer a data race must be reported, or the concurrency tests prove nothing
if(DICXX_TSAN)
    add_executable(tsan_control support/tsan_control.cpp)
    target_link_libraries(tsan_control PRIVATE dicxx_warnings)
    add_test(NAME tsan.control COMMAND tsan_control)
    set_tests_properties(tsan.control PROPERTIES PASS_REGULAR_EXPRESSION "ThreadSanitizer: data race")
endif()

# every area of the library has a directory of tests with a CMakeLists.txt of its own
foreach(area solver gore functoid core cli roles)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${area}/CMakeLists.txt)
        add_subdirectory(${area})
    endif()
endforeach()
