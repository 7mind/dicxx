# dicxx_add_example(<name> <source>...): an example program that is built with the tests
function(dicxx_add_example name)
    add_executable(example_${name} ${ARGN})
    target_link_libraries(example_${name} PRIVATE dicxx::dicxx dicxx_warnings)
endfunction()

# An example whose output is quoted in the documentation prints what its output.txt says.
function(dicxx_example_output name)
    add_test(NAME example.${name}.output
        COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:example_${name}>
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/${name}/output.txt
                -P ${PROJECT_SOURCE_DIR}/cmake/CompareOutput.cmake)
endfunction()

# The quickstart is what README.md shows, word for word: the library as it is used with static
# reflection, with an annotation and with verify_static. Without static reflection neither is
# there, so the program is absent; that README.md quotes it is checked all the same.
if(DICXX_REFLECTION)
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
