# The tests of dicxx::solver: Gore's tests of its solver, ported, and the recorded answers of
# upstream distage.

# the test model itself: the protocol, the parser of a corpus, the random source
dicxx_add_test(test_solver_model model_test.cpp)

dicxx_add_test(test_solver_solve solve_test.cpp)

dicxx_add_test(test_solver_verify verify_test.cpp)
if(DICXX_SANITIZE)
    # the largest problem of the scale test is left to the optimised build
    target_compile_definitions(test_solver_verify PRIVATE DICXX_TEST_SANITIZED)
endif()
