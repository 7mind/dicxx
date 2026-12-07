# The replay of the corpus of upstream distage through the public API reads the text that the tests
# of the solver unpack into the build tree: the path is a variable of that directory.
get_directory_property(dicxx_corpus_api_text DIRECTORY ${PROJECT_SOURCE_DIR}/tests/solver DEFINITION DICXX_SOLVER_CORPUS)
if(NOT dicxx_corpus_api_text OR NOT TARGET solver_corpus)
    message(FATAL_ERROR "test_core_corpus_api_test needs the corpus that tests/solver unpacks")
endif()
add_dependencies(test_core_corpus_api_test solver_corpus)
target_compile_definitions(test_core_corpus_api_test PRIVATE DICXX_SOLVER_CORPUS="${dicxx_corpus_api_text}")

# Under the sanitizers this program replays all 56,459 cases, three times over. It is optimised a
# little there: the checks of the sanitizers stay, and the run takes a third of the time.
if(DICXX_SANITIZE)
    target_compile_options(test_core_corpus_api_test PRIVATE -O1)
endif()
