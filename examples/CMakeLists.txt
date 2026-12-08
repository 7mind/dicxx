# dicxx_add_example(<name> <source>...): an example program that is built with the tests.
#
# An example is built as a user builds a program: without DICXX_CONSTRUCTOR_DETECTION, which the
# rest of the suite is built with (cmake/DicxxTesting.cmake). Without static reflection the
# library then reads no constructor that is not declared to it, so an example compiles only while
# every class that the library constructs says with dicxx_inject which constructor to use. What
# an example shows is then what a user writes for either frontend.
function(dicxx_add_example name)
    add_executable(example_${name} ${ARGN})
    target_link_libraries(example_${name} PRIVATE dicxx::dicxx dicxx_warnings)
    dicxx_without_detection(example_${name})
endfunction()

# dicxx_add_example_test(<name> <source>...): a test of an example. It compiles the headers of the
# example and is built like it, without DICXX_CONSTRUCTOR_DETECTION.
function(dicxx_add_example_test name)
    dicxx_add_test(${name} ${ARGN})
    dicxx_without_detection(${name})
endfunction()

# An example whose output is quoted in the documentation prints what its output.txt says.
function(dicxx_example_output name)
    add_test(NAME example.${name}.output
        COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:example_${name}>
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/${name}/output.txt
                -P ${PROJECT_SOURCE_DIR}/cmake/CompareOutput.cmake)
endfunction()

# The quickstart and the shop print with std::println (P2093). A standard library that has none,
# that of GCC 13, does not get the two programs, and the tests of what they print are absent with
# it. The launcher of the shop and the tests of the shop do not print in that way.
if(DICXX_STANDARD_LIBRARY_HAS_PRINT)
    dicxx_add_example(quickstart quickstart/main.cpp)
    dicxx_example_output(quickstart)
endif()

# README.md quotes the quickstart and what it prints
add_test(NAME readme.quotes.quickstart
    COMMAND ${CMAKE_COMMAND} -DDOCUMENT=${PROJECT_SOURCE_DIR}/README.md
            "-DQUOTED=${CMAKE_CURRENT_SOURCE_DIR}/quickstart/main.cpp;${CMAKE_CURRENT_SOURCE_DIR}/quickstart/output.txt"
            -P ${PROJECT_SOURCE_DIR}/cmake/CheckQuoted.cmake)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/shop/CMakeLists.txt)
    add_subdirectory(shop)
endif()
