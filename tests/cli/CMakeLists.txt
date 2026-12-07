# The tests of dicxx::cli: Gore's tests of its package cli, ported, and the recorded answers of the
# upstream command-line parser and help formatter.

# the corpus is stored compressed and unpacked into the build tree; the test reads the text
set(DICXX_CLI_CORPUS ${CMAKE_CURRENT_BINARY_DIR}/upstream-1.2.25.txt)
dicxx_decompress(cli_corpus ${CMAKE_CURRENT_SOURCE_DIR}/corpus/upstream-1.2.25.txt.gz ${DICXX_CLI_CORPUS})

dicxx_add_test(test_cli cli_test.cpp)
add_dependencies(test_cli cli_corpus)
target_compile_definitions(test_cli PRIVATE DICXX_CLI_CORPUS="${DICXX_CLI_CORPUS}")
