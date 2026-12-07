# A program of several translation units: the identity of a type is one static object, which the
# linker merges, so that a module defined in one unit is planned and produced in another.
dicxx_add_test(test_core_translation_units
    ${CMAKE_CURRENT_LIST_DIR}/tu/translation_units_test.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/definitions.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/use.cpp)

# Two units that print one type differently. Optimised also under the sanitizers: the defect this
# test was written for needs the hash of a type folded into the code of each unit.
dicxx_add_test(test_core_spelling
    ${CMAKE_CURRENT_LIST_DIR}/tu/spelling_test.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/spelling_short.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/spelling_long.cpp)
target_compile_options(test_core_spelling PRIVATE -O2)
