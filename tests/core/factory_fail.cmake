# factories that do not compile, and the words the library uses
function(dicxx_factory_misuse case expect)
    string(TOLOWER ${case} name)
    dicxx_add_compile_failure_test(
        NAME factory.misuse.${name}
        SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/factory_misuse.cpp
        DEFINITIONS MISUSE_${case}
        EXPECT "${expect}")
endfunction()

dicxx_factory_misuse(REPEATED_IN_FACTORY "the signature of the factory takes a type more than once")
dicxx_factory_misuse(REPEATED_IN_CONSTRUCTOR "the constructor takes a type of the factory's signature more than once")
dicxx_factory_misuse(ABSENT_IN_CONSTRUCTOR "the constructor has no parameter of a type that the factory's signature takes")
dicxx_factory_misuse(WRONG_NUMBER_OF_POSITIONS "needs one position for every parameter of the factory's signature")
dicxx_factory_misuse(POSITION_OUT_OF_RANGE "is not one of a parameter of the constructor, or is given twice")
dicxx_factory_misuse(POSITION_TWICE "is not one of a parameter of the constructor, or is given twice")
dicxx_factory_misuse(NOT_CALLABLE "a factory is made from a closure, a function object or a pointer to a function")

add_executable(factory_misuse_control ${CMAKE_CURRENT_LIST_DIR}/fail/factory_misuse.cpp)
target_compile_definitions(factory_misuse_control PRIVATE MISUSE_NONE)
target_link_libraries(factory_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME factory.misuse.control COMMAND factory_misuse_control)
