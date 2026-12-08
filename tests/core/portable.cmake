# docs/api.md and README.md show applications that both frontends compile: the files of doc/,
# which portable_test.cpp compiles and runs. The documents must quote them word for word.
set(dicxx_portable_pieces
    ${CMAKE_CURRENT_LIST_DIR}/doc/portable_axis.inc
    ${CMAKE_CURRENT_LIST_DIR}/doc/portable_classes.inc
    ${CMAKE_CURRENT_LIST_DIR}/doc/portable_module.inc
    ${CMAKE_CURRENT_LIST_DIR}/doc/portable_run.inc)
add_test(NAME docs.api.quotes
    COMMAND ${CMAKE_COMMAND} -DDOCUMENT=${PROJECT_SOURCE_DIR}/docs/api.md "-DQUOTED=${dicxx_portable_pieces}"
            -P ${PROJECT_SOURCE_DIR}/cmake/CheckQuoted.cmake)
add_test(NAME readme.quotes.portable
    COMMAND ${CMAKE_COMMAND} -DDOCUMENT=${PROJECT_SOURCE_DIR}/README.md
            -DQUOTED=${CMAKE_CURRENT_LIST_DIR}/doc/portable_short.inc
            -P ${PROJECT_SOURCE_DIR}/cmake/CheckQuoted.cmake)
