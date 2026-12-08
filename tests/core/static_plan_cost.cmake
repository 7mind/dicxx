# What plan_static costs the compiler does not follow the name of the source file: the compiler
# does not make the text of a plan. cost/static_plan_cost.cpp is compiled under a name of 2,000
# characters, with a limit on the operations of constant evaluation of about three times what its
# plan needs (2.4 million with GCC 16.2). When plan_static rendered the plan, the same file needed
# 32 million under this name, and 3.7 million under a name of one character.
#
# Clang counts steps and not operations: the plan needs 262,500 of them (Clang 23.1.5, under any
# name), and the limit is 800,000. GCC needs 2.5 million operations when it keeps the tables in the
# plan (DICXX_NO_REFLECTION).
string(REPEAT "n" 2000 dicxx_long_file_name)
set(dicxx_static_plan_cost
    ${CMAKE_CXX_COMPILER} -std=c++26 ${DICXX_FRONTEND_FLAGS} -fsyntax-only ${DICXX_PLAIN_DIAGNOSTICS}
    -I${PROJECT_SOURCE_DIR}/include "-DDICXX_TEST_FILE_NAME=\"${dicxx_long_file_name}.cpp\""
    # as the rest of the suite, see dicxx_warnings in cmake/DicxxTesting.cmake: the classes of the
    # file say nothing about their constructors
    -DDICXX_CONSTRUCTOR_DETECTION)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(dicxx_static_plan_limit -fconstexpr-steps=800000)
    set(dicxx_static_plan_low_limit -fconstexpr-steps=100000)
    set(dicxx_static_plan_limit_reached "constexpr evaluation hit maximum step limit")
else()
    set(dicxx_static_plan_limit -fconstexpr-ops-limit=8000000)
    set(dicxx_static_plan_low_limit -fconstexpr-ops-limit=1000000)
    set(dicxx_static_plan_limit_reached "-fconstexpr-ops-limit=")
endif()
add_test(NAME static_plan.cost.long_file_name
    COMMAND ${dicxx_static_plan_cost} ${dicxx_static_plan_limit} ${CMAKE_CURRENT_LIST_DIR}/cost/static_plan_cost.cpp)

# the control: the limit is counted where the plan is made, so a limit below what the plan needs
# stops the compilation
add_test(NAME static_plan.cost.control
    COMMAND ${dicxx_static_plan_cost} ${dicxx_static_plan_low_limit} ${CMAKE_CURRENT_LIST_DIR}/cost/static_plan_cost.cpp)
set_tests_properties(static_plan.cost.control PROPERTIES PASS_REGULAR_EXPRESSION "${dicxx_static_plan_limit_reached}")
