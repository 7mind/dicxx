# What plan_static costs the compiler does not follow the name of the source file: the compiler
# does not make the text of a plan. cost/static_plan_cost.cpp is compiled under a name of 2,000
# characters, with a limit on the operations of constant evaluation of about three times what its
# plan needs (2.4 million with GCC 16.2). When plan_static rendered the plan, the same file needed
# 32 million under this name, and 3.7 million under a name of one character.
string(REPEAT "n" 2000 dicxx_long_file_name)
set(dicxx_static_plan_cost
    ${CMAKE_CXX_COMPILER} -std=c++26 ${DICXX_FRONTEND_FLAGS} -fsyntax-only ${DICXX_PLAIN_DIAGNOSTICS}
    -I${PROJECT_SOURCE_DIR}/include "-DDICXX_TEST_FILE_NAME=\"${dicxx_long_file_name}.cpp\"")
add_test(NAME static_plan.cost.long_file_name
    COMMAND ${dicxx_static_plan_cost} -fconstexpr-ops-limit=8000000 ${CMAKE_CURRENT_LIST_DIR}/cost/static_plan_cost.cpp)

# the control: the limit is counted where the plan is made, so a limit below what the plan needs
# stops the compilation
add_test(NAME static_plan.cost.control
    COMMAND ${dicxx_static_plan_cost} -fconstexpr-ops-limit=1000000 ${CMAKE_CURRENT_LIST_DIR}/cost/static_plan_cost.cpp)
set_tests_properties(static_plan.cost.control PROPERTIES PASS_REGULAR_EXPRESSION "-fconstexpr-ops-limit=")
