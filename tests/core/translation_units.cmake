# A program of several translation units: the identity of a type is one static object, which the
# linker merges, so that a module defined in one unit is planned and produced in another.
dicxx_add_test(test_core_translation_units
    ${CMAKE_CURRENT_LIST_DIR}/tu/translation_units_test.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/definitions.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tu/use.cpp)
