# The answers of Gore's solver, recorded by tools/record-gore, replayed against dicxx::solver.
# The corpus is stored compressed and unpacked into the build tree; the test reads the text.
set(gore_corpus ${CMAKE_CURRENT_BINARY_DIR}/gore-solver-742f5dd.txt)
dicxx_decompress(gore_solver_corpus ${CMAKE_CURRENT_SOURCE_DIR}/corpus/gore-solver-742f5dd.txt.gz ${gore_corpus})

dicxx_add_test(test_gore_replay replay_test.cpp)
add_dependencies(test_gore_replay gore_solver_corpus)
target_compile_definitions(test_gore_replay PRIVATE
    DICXX_GORE_CORPUS="${gore_corpus}"
    DICXX_GORE_RECORDER="${PROJECT_SOURCE_DIR}/tools/record-gore/main.go")

# The replay takes seconds, and about two minutes with the sanitizers. A solver that has lost the
# bounds of its search does not come back from the large problems: that is a failure, not a wait.
set(gore_replay_timeout_seconds 600)
set_tests_properties(test_gore_replay PROPERTIES TIMEOUT ${gore_replay_timeout_seconds})
