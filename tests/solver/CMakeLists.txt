# The tests of dicxx::solver: Gore's tests of its solver, ported, and the recorded answers of
# upstream distage.

# the test model itself: the protocol, the parser of a corpus, the random source
dicxx_add_test(test_solver_model model_test.cpp)

# What formats a std::vector in the messages of these tests where the standard library does not
# format a range, as those of GCC 13 and 14 do not. It is the same code for every standard
# library, and its test is compiled and run under every preset.
dicxx_add_test(test_solver_listed listed_test.cpp)

dicxx_add_test(test_solver_solve solve_test.cpp)

dicxx_add_test(test_solver_verify verify_test.cpp)
if(DICXX_SANITIZE OR DICXX_TSAN)
    # the largest problem of the scale test is left to the builds without a sanitizer
    target_compile_definitions(test_solver_verify PRIVATE DICXX_TEST_SANITIZED)
endif()

# the recorded answers of upstream distage are stored compressed and replayed from the text
set(DICXX_SOLVER_CORPUS ${CMAKE_CURRENT_BINARY_DIR}/distage-1.2.25.txt)
dicxx_decompress(solver_corpus ${CMAKE_CURRENT_SOURCE_DIR}/corpus/distage-1.2.25.txt.gz ${DICXX_SOLVER_CORPUS})
dicxx_add_test(test_solver_corpus corpus_test.cpp)
add_dependencies(test_solver_corpus solver_corpus)
target_compile_definitions(test_solver_corpus PRIVATE DICXX_SOLVER_CORPUS="${DICXX_SOLVER_CORPUS}")

# the same solver during constant evaluation: the static assertions are checked when the program
# is built
dicxx_add_test(test_solver_constexpr constexpr_test.cpp constexpr_failure_test.cpp)
# The largest evaluation of constexpr_test.cpp, the cases of the upstream injector test, takes
# about 2,800,000 steps of Clang 23.1.5 (measured by bisection of the limit).
dicxx_constexpr_steps(test_solver_constexpr 4194304)

# the message of a verification that fails during constant evaluation is computed from the verdict
# and must be in the output of the compiler. Clang names the condition that did not hold before
# the message.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(dicxx_solver_failed_assertion "static assertion failed due to requirement 'report_of_holes.empty()': ")
else()
    set(dicxx_solver_failed_assertion "static assertion failed: ")
endif()
dicxx_add_compile_failure_test(
    NAME test_solver_constexpr.message
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/constexpr_failure_test.cpp
    DEFINITIONS DICXX_SOLVER_TEST_FAILING_ASSERTION
    EXPECT "${dicxx_solver_failed_assertion}the module does not verify: missing binding of K under x0:v0,x1:v0; "
)

# The solver alone: compiled as C++23, without -freflection and without the rest of the library.
# The target does not link dicxx::dicxx, which would bring both.
add_executable(solver_standalone standalone.cpp)
target_include_directories(solver_standalone PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(solver_standalone PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
target_link_libraries(solver_standalone PRIVATE dicxx_warnings)
add_test(NAME solver.standalone COMMAND solver_standalone)
