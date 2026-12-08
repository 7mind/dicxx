# Mistakes in definitions that Gore reports as definition errors and that the compiler refuses here:
# the words of the library's diagnostics are part of its interface. The cases and the Go tests they
# come from are in fail/module_misuse.cpp.
function(dicxx_core_module_misuse case expect)
    string(TOLOWER ${case} name)
    dicxx_add_compile_failure_test(
        NAME core.module.misuse.${name}
        SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/module_misuse.cpp
        DEFINITIONS MISUSE_${case}
        EXPECT "${expect}")
endfunction()

set(dicxx_core_module_unusable_axis
    "dicxx: an enumeration that serves as an axis needs at least one enumerator that is a choice, and its choices need different values and different names")

dicxx_core_module_misuse(NO_IMPLEMENTATION "dicxx: int is not a class: bind it with a value or with a function")
dicxx_core_module_misuse(NO_IMPLEMENTATION_OF_AN_INTERFACE
    "dicxx: fixtures::Repository is abstract and cannot be constructed: bind an implementation of it")
dicxx_core_module_misuse(NOT_A_FUNCTION "dicxx: a functoid is made from a function, a closure or a function object")
dicxx_core_module_misuse(RESULT_NOT_ASSIGNABLE
    "dicxx: a provider that produces fixtures::Service cannot make the component fixtures::Repository: fixtures::Repository is neither that type, nor a base class of it or of what it points to, nor implicitly constructible from it")
dicxx_core_module_misuse(FUNCTOID_NOT_ASSIGNABLE
    "dicxx: a provider that produces fixtures::Service cannot make the component fixtures::Repository")
dicxx_core_module_misuse(REFERENCE_NOT_ASSIGNABLE
    "dicxx: a provider that produces fixtures::Logger& cannot make the component fixtures::Repository")
dicxx_core_module_misuse(RESOURCE_OF_ANOTHER_TYPE
    "dicxx: a provider that produces dicxx::Resource<fixtures::PgRepo> cannot make the component fixtures::Logger")
dicxx_core_module_misuse(RELEASE_OF_ANOTHER_TYPE
    "dicxx: from_resource takes a function that returns a value and a function that releases it, callable with a reference to that value")
dicxx_core_module_misuse(ALIAS_OF_ANOTHER_TYPE
    "dicxx: a provider that produces fixtures::PgRepo& cannot make the component fixtures::Logger")
# another key for a component means the same object: what would be a copy is refused
dicxx_core_module_misuse(ALIAS_THAT_WOULD_BE_A_COPY
    "dicxx: aliased<misuse::PortText>() gives the same component another key: misuse::PortText must be misuse::Port or a base class of it")
dicxx_core_module_misuse(USE_THAT_WOULD_BE_A_COPY
    "dicxx: use<misuse::Port>() makes the component of that key the misuse::PortText: misuse::Port must be misuse::PortText or a class derived from it")
dicxx_core_module_misuse(ELEMENT_USE_THAT_WOULD_BE_A_COPY
    "dicxx: use<misuse::Port>() makes the component of that key the misuse::PortText: misuse::Port must be misuse::PortText or a class derived from it")
dicxx_core_module_misuse(ELEMENT_OF_ANOTHER_TYPE
    "dicxx: a provider that produces fixtures::Service cannot make the component fixtures::Plugin")
dicxx_core_module_misuse(ELEMENT_REFERENCE_OF_ANOTHER_TYPE
    "dicxx: a provider that produces fixtures::Logger& cannot make the component fixtures::Plugin")
dicxx_core_module_misuse(MODIFICATION_WITHOUT_A_FUNCTION "dicxx: a modification needs its function: call by(...)")
dicxx_core_module_misuse(MODIFICATION_RESULT_OF_ANOTHER_TYPE
    "dicxx: a provider that produces fixtures::Dsn cannot make the component fixtures::Logger")
dicxx_core_module_misuse(MODIFICATION_NOT_A_FUNCTION
    "dicxx: a functoid is made from a function, a closure or a function object")
dicxx_core_module_misuse(AXIS_WITHOUT_CHOICES "${dicxx_core_module_unusable_axis}")
# Two enumerators with one value are seen with static reflection only: without it the compiler is
# asked what it prints for the value, and it prints one of them (tests/core/enumerators_test.cpp
# shows that the axis then has one choice for the two).
if(DICXX_REFLECTION)
    dicxx_core_module_misuse(AXIS_WITH_ONE_VALUE_TWICE "${dicxx_core_module_unusable_axis}")
endif()
dicxx_core_module_misuse(AXIS_WITH_ONE_NAME_TWICE "${dicxx_core_module_unusable_axis}")
dicxx_core_module_misuse(AXIS_WITH_NO_CHOICE_LEFT "${dicxx_core_module_unusable_axis}")
set(dicxx_core_module_separator_in_a_name
    "dicxx: the name of an axis and the names of its choices must not contain ':', ',' or whitespace")
dicxx_core_module_misuse(AXIS_NAME_WITH_A_COLON "${dicxx_core_module_separator_in_a_name}")
dicxx_core_module_misuse(AXIS_NAME_WITH_A_SPACE "${dicxx_core_module_separator_in_a_name}")
dicxx_core_module_misuse(CHOICE_NAME_WITH_A_COMMA "${dicxx_core_module_separator_in_a_name}")
dicxx_core_module_misuse(CHOICE_NAME_WITH_A_TAB "${dicxx_core_module_separator_in_a_name}")
dicxx_core_module_misuse(AXIS_NAME_WITH_A_LINE_BREAK "${dicxx_core_module_separator_in_a_name}")
dicxx_core_module_misuse(CHOICE_NAME_WITH_A_CARRIAGE_RETURN "${dicxx_core_module_separator_in_a_name}")
if(DICXX_REFLECTION)
    # the constructor of dicxx::named refuses an empty name with an exception during constant evaluation
    dicxx_core_module_misuse(AXIS_WITHOUT_A_NAME "dicxx::named needs a name that is not empty")
    dicxx_core_module_misuse(CHOICE_WITHOUT_A_NAME "dicxx::named needs a name that is not empty")
else()
    # an AxisDeclaration is held to the same rule where the enumeration is used as an axis
    set(dicxx_core_module_empty_name
        "dicxx: a name that the AxisDeclaration of an enumeration gives (dicxx_axis) must not be empty")
    dicxx_core_module_misuse(AXIS_WITHOUT_A_NAME "${dicxx_core_module_empty_name}")
    dicxx_core_module_misuse(CHOICE_WITHOUT_A_NAME "${dicxx_core_module_empty_name}")
endif()

# An AxisDeclaration is read by both frontends and held to the same rules by both.
set(dicxx_core_module_empty_declared_name
    "dicxx: a name that the AxisDeclaration of an enumeration gives (dicxx_axis) must not be empty")
dicxx_core_module_misuse(AXIS_DECLARED_WITHOUT_A_NAME "${dicxx_core_module_empty_declared_name}")
dicxx_core_module_misuse(CHOICE_DECLARED_WITHOUT_A_NAME "${dicxx_core_module_empty_declared_name}")
dicxx_core_module_misuse(AXIS_DECLARED_WITH_A_COLON "${dicxx_core_module_separator_in_a_name}")
dicxx_core_module_misuse(CHOICE_DECLARED_WITH_THE_NAME_OF_ANOTHER "${dicxx_core_module_unusable_axis}")
dicxx_core_module_misuse(AXIS_DECLARED_WITH_NO_CHOICE_LEFT "${dicxx_core_module_unusable_axis}")
dicxx_core_module_misuse(AXIS_DECLARATION_OF_NO_ENUMERATOR
    "dicxx: the AxisDeclaration of an enumeration (dicxx_axis) must speak of its enumerators only")
if(NOT DICXX_REFLECTION)
    # Static reflection finds an enumerator whatever its value is. Without it the enumerators are
    # looked for among the values of a range, and the diagnostic says so.
    dicxx_core_module_misuse(AXIS_DECLARATION_OF_A_DISTANT_ENUMERATOR
        "dicxx: the AxisDeclaration of an enumeration (dicxx_axis) must speak of its enumerators only; without static reflection those are the ones with a value from DICXX_ENUMERATOR_MIN to DICXX_ENUMERATOR_MAX")
else()
    add_executable(core_module_distant_enumerator ${CMAKE_CURRENT_LIST_DIR}/fail/module_misuse.cpp)
    target_compile_definitions(core_module_distant_enumerator PRIVATE MISUSE_AXIS_DECLARATION_OF_A_DISTANT_ENUMERATOR)
    target_link_libraries(core_module_distant_enumerator PRIVATE dicxx::dicxx dicxx_warnings)
    target_include_directories(core_module_distant_enumerator PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    add_test(NAME core.module.misuse.axis_declaration_of_a_distant_enumerator.compiles COMMAND core_module_distant_enumerator)
endif()

# the control: the same file compiles when the definitions are correct, with an axis and a choice
# that dicxx::named names
add_executable(core_module_misuse_control ${CMAKE_CURRENT_LIST_DIR}/fail/module_misuse.cpp)
target_compile_definitions(core_module_misuse_control PRIVATE MISUSE_NONE)
target_link_libraries(core_module_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
target_include_directories(core_module_misuse_control PRIVATE ${PROJECT_SOURCE_DIR}/tests)
add_test(NAME core.module.misuse.control COMMAND core_module_misuse_control)
