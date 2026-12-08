dicxx_add_test(test_type_id type_id_test.cpp)
dicxx_add_test(test_type_name type_name_test.cpp)
dicxx_add_test(test_functoid_extraction extraction_test.cpp)
dicxx_add_test(test_functoid_combinators combinators_test.cpp)
dicxx_add_test(test_functoid_compile_time compile_time_test.cpp)
dicxx_add_test(test_functoid_explicit_signature explicit_signature_test.cpp)
dicxx_add_test(test_functoid_injection injection_test.cpp)

# The readers of the frontend without static reflection are the same code for every compiler:
# their tests are compiled with DICXX_NO_REFLECTION by a compiler that has reflection too, and so
# run under every preset.
dicxx_add_test(test_functoid_readers readers_test.cpp)
target_compile_definitions(test_functoid_readers PRIVATE DICXX_NO_REFLECTION)
# their decisions once more as static assertions alone, for tools/mutants
dicxx_add_test(test_functoid_reader_decisions reader_decisions_test.cpp)
target_compile_definitions(test_functoid_reader_decisions PRIVATE DICXX_NO_REFLECTION)

# what the library refuses at compile time, and the words it uses
function(dicxx_functoid_misuse case expect)
    string(TOLOWER ${case} name)
    dicxx_add_compile_failure_test(
        NAME functoid.misuse.${name}
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/fail/misuse.cpp
        DEFINITIONS MISUSE_${case}
        EXPECT "${expect}")
endfunction()

dicxx_functoid_misuse(RVALUE_PARAMETER "would take a component by rvalue reference")
dicxx_functoid_misuse(VALUE_OF_NONCOPYABLE "is taken by value, which copies the component, and that type cannot be copied")
dicxx_functoid_misuse(GENERIC_LAMBDA "has a call operator template")
dicxx_functoid_misuse(MUTABLE_LAMBDA "is not const (a mutable lambda?)")
dicxx_functoid_misuse(NOT_CALLABLE "a functoid is made from a function, a closure or a function object; int is none of them")
if(DICXX_REFLECTION)
    dicxx_functoid_misuse(SEVERAL_CONSTRUCTORS "misuse::TwoConstructors has several constructors: annotate the one to use")
    dicxx_functoid_misuse(SEVERAL_MARKED "misuse::TwoMarked has several constructors annotated with")
else()
    # Without static reflection the class is found to be constructible from one argument and from
    # two, which is all that is known: the message says so, and names dicxx_inject. There is no
    # annotation, and so no class with two of them.
    dicxx_functoid_misuse(SEVERAL_CONSTRUCTORS
        "misuse::TwoConstructors has several constructors, or one with default arguments, and without static reflection nothing says which to use: declare the constructor to use in the class, 'using dicxx_inject = void(Config&, Logger&);'")
endif()
dicxx_functoid_misuse(ABSTRACT "misuse::Abstract is abstract and cannot be constructed")
dicxx_functoid_misuse(NO_PUBLIC_CONSTRUCTOR "misuse::Hidden has no public constructor")
dicxx_functoid_misuse(AGGREGATE_WITH_BASE "misuse::AggregateWithBase is an aggregate with base classes")
dicxx_functoid_misuse(NOT_A_CLASS "int is not a class: bind it with a value or with a function")
dicxx_functoid_misuse(RVALUE_RESULT "a provider must not return an rvalue reference")
dicxx_functoid_misuse(CONST_REFERENCE_RESULT "a reference to a const object")
dicxx_functoid_misuse(MEMBER_FUNCTION "takes a free function or a static member function")
dicxx_functoid_misuse(NOT_A_FUNCTION "takes a free function or a static member function")
dicxx_functoid_misuse(NO_SUCH_CONSTRUCTOR "misuse::TwoConstructors has no constructor that can be called with (int, int, int)")
dicxx_functoid_misuse(SIGNATURE_NOT_CALLABLE "cannot be called as int(misuse::Component&)")
dicxx_functoid_misuse(SIGNATURE_OF_A_NUMBER "functoid<Signature>(callable) takes a closure or a function object")
# C++ refuses the call; the library chooses neither constructor
if(DICXX_REFLECTION)
    dicxx_functoid_misuse(AMBIGUOUS_CONSTRUCTOR_CALL "is ambiguous")
else()
    # without static reflection the library asks whether the call that dicxx_inject names is one
    # that C++ accepts, and says that it is none
    dicxx_functoid_misuse(AMBIGUOUS_CONSTRUCTOR_CALL
        "Ambiguous declares with dicxx_inject a constructor that it does not have")
endif()

# The member alias dicxx_inject, which both frontends read. A class that is not constructible from
# what it declares is refused by both; the words after "does not have" say what each of them knows.
dicxx_functoid_misuse(INJECT_NOT_A_SIGNATURE
    "misuse::Declares declares dicxx_inject, which must be a function type with the parameter types of the constructor to use: 'using dicxx_inject = void(Config&, Logger&);'")
if(DICXX_REFLECTION)
    set(dicxx_functoid_declared_missing
        " declares with dicxx_inject a constructor that it does not have: no public constructor is declared with exactly the parameter types that the alias names")
else()
    set(dicxx_functoid_declared_missing
        " declares with dicxx_inject a constructor that it does not have: it cannot be constructed from components with a call of the parameter types that the alias names")
endif()
dicxx_functoid_misuse(INJECT_NO_SUCH_CONSTRUCTOR "misuse::Declares${dicxx_functoid_declared_missing}")
dicxx_functoid_misuse(INJECT_A_PRIVATE_CONSTRUCTOR "misuse::Declares${dicxx_functoid_declared_missing}")
dicxx_functoid_misuse(INJECT_OF_THE_BASE "misuse::Derived${dicxx_functoid_declared_missing}")
set(dicxx_functoid_declared_members
    "misuse::Declares is an aggregate, and the parameter types of its dicxx_inject are not the types of its data members in the order of their declaration")
dicxx_functoid_misuse(INJECT_OTHER_MEMBERS "${dicxx_functoid_declared_members}")
dicxx_functoid_misuse(INJECT_FEWER_MEMBERS "${dicxx_functoid_declared_members}")
dicxx_functoid_misuse(INJECT_AN_EMPTY_NAME "dicxx: dicxx::NamedParameter needs a name that is not empty")
dicxx_functoid_misuse(INJECT_AN_RVALUE "a parameter of type misuse::Component&& would take a component by rvalue reference")
dicxx_functoid_misuse(INJECT_INTO_AN_ABSTRACT_CLASS "misuse::Declares is abstract and cannot be constructed")

# the control: the same file compiles when the use is correct
add_executable(functoid_misuse_control fail/misuse.cpp)
target_compile_definitions(functoid_misuse_control PRIVATE MISUSE_NONE)
target_link_libraries(functoid_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME functoid.misuse.control COMMAND functoid_misuse_control)

# What the readers of the frontend without static reflection refuse, and the words they use: under
# every preset, as their tests above. Most of the classes are read by static reflection.
function(dicxx_functoid_reader_misuse case expect)
    string(TOLOWER ${case} name)
    dicxx_add_compile_failure_test(
        NAME functoid.readers.misuse.${name}
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/fail/readers_misuse.cpp
        DEFINITIONS MISUSE_${case} DICXX_NO_REFLECTION ${ARGN}
        EXPECT "${expect}")
endfunction()

# every message about a constructor that is not found ends with the forms that say it
set(dicxx_functoid_explicit_forms
    ": declare the constructor to use in the class, 'using dicxx_inject = void(Config&, Logger&);' with its own parameter types, or bind the type with constructor_with<T, Parameters...>() or with a function")
set(dicxx_functoid_not_found
    " has no public constructor that components could be passed to and that is found without static reflection, which is the one that takes up to 16 components by reference, by pointer or as copies${dicxx_functoid_explicit_forms}")
dicxx_functoid_reader_misuse(SAME_NUMBER_OF_PARAMETERS "dicxx: misuse::SameNumberOfParameters${dicxx_functoid_not_found}")
dicxx_functoid_reader_misuse(PRIVATE_CONSTRUCTOR "dicxx: misuse::Private${dicxx_functoid_not_found}")
# with static reflection the library says that the type of the parameter cannot be copied
dicxx_functoid_reader_misuse(VALUE_THAT_CANNOT_BE_COPIED "dicxx: misuse::UniqueByValue${dicxx_functoid_not_found}")
dicxx_functoid_reader_misuse(DEFAULT_ARGUMENT
    "dicxx: misuse::DefaultArgument has several constructors, or one with default arguments, and without static reflection nothing says which to use${dicxx_functoid_explicit_forms}")
dicxx_functoid_reader_misuse(CONSTRUCTOR_TEMPLATE
    "dicxx: misuse::ForwardingTemplate has no public constructor that components could be passed to but a constructor template, which takes an argument of any type and so has no parameters to read${dicxx_functoid_explicit_forms}")
dicxx_functoid_reader_misuse(VARIANT_BY_VALUE
    "dicxx: misuse::VariantByValue has a constructor with a parameter that cannot be read without static reflection: its type is made from an argument in several ways (a std::variant that is taken by value?)${dicxx_functoid_explicit_forms}")
dicxx_functoid_reader_misuse(RVALUE_PARAMETER_OF_A_CONSTRUCTOR
    "dicxx: a parameter of type misuse::Config&& would take a component by rvalue reference")
dicxx_functoid_reader_misuse(CONSTRUCTOR_NOT_DECLARED
    "dicxx: misuse::OneConstructor declares no dicxx_inject, and DICXX_NO_CONSTRUCTOR_DETECTION says not to look for its constructor${dicxx_functoid_explicit_forms}"
    DICXX_NO_CONSTRUCTOR_DETECTION)
dicxx_functoid_reader_misuse(SEVERAL_CALL_OPERATORS
    "dicxx: misuse::Overloaded has several call operators, or a call operator template that is not recognised as one without static reflection: wrap the one to use in a lambda, or declare the types of its parameters")
dicxx_functoid_reader_misuse(CALL_OPERATORS_OF_A_FINAL_CLASS
    "dicxx: misuse::FinalWithSeveral has no call operator that can be read: none, or several, which is all that is told about a final class without static reflection")
dicxx_functoid_reader_misuse(VOLATILE_CALL_OPERATOR
    "dicxx: the call operator of misuse::Volatile is of a form that is not read without static reflection (volatile, or with an ellipsis): wrap it in a lambda")
dicxx_functoid_reader_misuse(NO_CALL_OPERATOR "dicxx: misuse::NoCallOperator has no call operator")
# static reflection reads the function that stands beside the template
dicxx_functoid_reader_misuse(FUNCTION_BESIDE_A_TEMPLATE
    "dicxx: misuse::FunctionBesideATemplate has a call operator template (a generic lambda?): its parameters cannot be read")
dicxx_functoid_reader_misuse(MEMBER_FUNCTION
    "dicxx: functoid<F>() takes a free function or a static member function, as a pointer")

# the controls: the same file compiles when the use is correct, with the search for a constructor
# and without it (DICXX_NO_CONSTRUCTOR_DETECTION)
foreach(control IN ITEMS readers_misuse_control readers_misuse_control_without_detection)
    add_executable(functoid_${control} fail/readers_misuse.cpp)
    target_compile_definitions(functoid_${control} PRIVATE MISUSE_NONE DICXX_NO_REFLECTION)
    target_link_libraries(functoid_${control} PRIVATE dicxx::dicxx dicxx_warnings)
endforeach()
target_compile_definitions(functoid_readers_misuse_control_without_detection PRIVATE DICXX_NO_CONSTRUCTOR_DETECTION)
add_test(NAME functoid.readers.misuse.control COMMAND functoid_readers_misuse_control)
add_test(NAME functoid.readers.misuse.control_without_detection COMMAND functoid_readers_misuse_control_without_detection)
