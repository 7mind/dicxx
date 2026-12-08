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

# Two units that print one type with two lengths, each in its own way: the name is what one of
# them prints. The frontend without static reflection is where this went wrong, so the program is
# built for it as well by a compiler that has reflection, and so runs under its sanitizers too.
set(dicxx_names_test
    ${CMAKE_CURRENT_LIST_DIR}/tu/names_test.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/names_first.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/names_second.cpp)
dicxx_add_test(test_core_names ${dicxx_names_test})
if(DICXX_REFLECTION)
    dicxx_add_test(test_core_names_without_reflection ${dicxx_names_test})
    target_compile_definitions(test_core_names_without_reflection PRIVATE DICXX_NO_REFLECTION)
endif()
