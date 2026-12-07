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

# the recorded answers of upstream distage are stored compressed and replayed from the text
set(DICXX_SOLVER_CORPUS ${CMAKE_CURRENT_BINARY_DIR}/distage-1.2.25.txt)
dicxx_decompress(solver_corpus ${CMAKE_CURRENT_SOURCE_DIR}/corpus/distage-1.2.25.txt.gz ${DICXX_SOLVER_CORPUS})
dicxx_add_test(test_solver_corpus corpus_test.cpp)
add_dependencies(test_solver_corpus solver_corpus)
target_compile_definitions(test_solver_corpus PRIVATE DICXX_SOLVER_CORPUS="${DICXX_SOLVER_CORPUS}")
