dicxx_add_test(test_harness support/harness_test.cpp)

# a failing check must fail the program, or no other test means anything
dicxx_add_test(test_harness_failure support/harness_failure_test.cpp)
set_tests_properties(test_harness_failure PROPERTIES WILL_FAIL TRUE)

# every area of the library has a directory of tests with a CMakeLists.txt of its own
foreach(area solver gore functoid core)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${area}/CMakeLists.txt)
        add_subdirectory(${area})
    endif()
endforeach()
