# detection_test.cpp holds the detection of constructors, which DICXX_CONSTRUCTOR_DETECTION asks
# for, against static reflection: classes that both read alike, and classes with a constructor
# that the detection cannot see, which it makes by another one. The glob of CMakeLists.txt builds
# the file with the frontend of the build and with the macro, as the rest of the suite. Here are
# the two other builds of it.

# Where the build has static reflection: the detection, by the same compiler.
if(DICXX_REFLECTION)
    dicxx_add_test(test_core_detection_without_reflection ${CMAKE_CURRENT_LIST_DIR}/detection_test.cpp)
    target_compile_definitions(test_core_detection_without_reflection PRIVATE DICXX_NO_REFLECTION)
endif()

# What a user of the frontend without static reflection has, under every preset: the detection is
# not asked for, and every one of the classes is refused.
dicxx_add_test(test_core_detection_not_asked_for ${CMAKE_CURRENT_LIST_DIR}/detection_test.cpp)
target_compile_definitions(test_core_detection_not_asked_for PRIVATE DICXX_NO_REFLECTION)
dicxx_without_detection(test_core_detection_not_asked_for)

# The refusal as the compiler prints it, for three of the classes: one that the detection would
# make by an inherited constructor where static reflection reads its own, one whose own constructor
# takes a std::any by value, and one that static reflection refuses and the detection would read.
# The first two are definitions of a module: the message is that of
# functoid.readers.misuse.constructor_not_declared, which asks for the functoid alone.
function(dicxx_core_detection_not_asked_for case class)
    string(TOLOWER ${case} name)
    dicxx_add_compile_failure_test(
        NAME core.detection.not_asked_for.${name}
        SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/detection_not_asked_for.cpp
        DEFINITIONS MISUSE_${case} DICXX_NO_REFLECTION
        EXPECT "dicxx: unseen::${class} does not say how it is constructed, and without static reflection the library reads no constructor that is not declared to it: declare the constructor to use in the class, 'using dicxx_inject = void(Config&, Logger&);' with its own parameter types, or bind the type with constructor_with<T, Parameters...>() or with a function. DICXX_CONSTRUCTOR_DETECTION, defined before the first header of the library in every translation unit, lets the library look for the constructor instead: docs/reflection.md, \"What the detection cannot see\", says what it does not find"
        WITHOUT_DETECTION)
endfunction()
dicxx_core_detection_not_asked_for(CACHED Cached)
dicxx_core_detection_not_asked_for(AUDITED Audited)
dicxx_core_detection_not_asked_for(TWO_OF_WHICH_ONE_IS_SEEN TwoOfWhichOneIsSeen)

# the control: the same file compiles and runs, without the macro, when the class declares its
# constructor or the binding names the parameter types
add_executable(core_detection_not_asked_for_control ${CMAKE_CURRENT_LIST_DIR}/fail/detection_not_asked_for.cpp)
target_compile_definitions(core_detection_not_asked_for_control PRIVATE MISUSE_NONE DICXX_NO_REFLECTION)
target_link_libraries(core_detection_not_asked_for_control PRIVATE dicxx::dicxx dicxx_warnings)
target_include_directories(core_detection_not_asked_for_control PRIVATE ${PROJECT_SOURCE_DIR}/tests)
dicxx_without_detection(core_detection_not_asked_for_control)
add_test(NAME core.detection.not_asked_for.control COMMAND core_detection_not_asked_for_control)

# docs/reflection.md shows the first of the classes, the file of doc/ that detection_fixtures.hpp
# includes, and the two lines of a class that declares its constructor, which portable_test.cpp
# compiles. The document must quote both word for word.
add_test(NAME docs.reflection.quotes
    COMMAND ${CMAKE_COMMAND} -DDOCUMENT=${PROJECT_SOURCE_DIR}/docs/reflection.md
            "-DQUOTED=${CMAKE_CURRENT_LIST_DIR}/doc/unseen_constructor.inc;${CMAKE_CURRENT_LIST_DIR}/doc/portable_constructor.inc"
            -P ${PROJECT_SOURCE_DIR}/cmake/CheckQuoted.cmake)
