dicxx_add_test(test_type_id type_id_test.cpp)
dicxx_add_test(test_type_name type_name_test.cpp)
dicxx_add_test(test_functoid_extraction extraction_test.cpp)
dicxx_add_test(test_functoid_combinators combinators_test.cpp)
dicxx_add_test(test_functoid_compile_time compile_time_test.cpp)
dicxx_add_test(test_functoid_explicit_signature explicit_signature_test.cpp)
dicxx_add_test(test_functoid_injection injection_test.cpp)

# Which frontend a compiler gets. A compiler that has static reflection behind a flag (GCC 16)
# accepts an annotation without the flag and keeps nothing of it: a program that names a component
# with one would be wired without the name. So the library does not compile there without the
# flag, unless DICXX_NO_REFLECTION asks for the frontend without reflection, and in that frontend
# the annotations of the library do not compile. These tests say themselves what the compiler is
# given. Clang 23 has no annotations at all (probes/annotation_without_reflection.cpp).
if(DICXX_COMPILER_HAS_REFLECTION)
    set(dicxx_frontend_choice ${CMAKE_CURRENT_SOURCE_DIR}/fail/frontend_choice.cpp)
    dicxx_add_compile_failure_test(
        NAME frontend.choice.flag_forgotten
        SOURCE ${dicxx_frontend_choice}
        FRONTEND NONE
        EXPECT "dicxx: this compiler has static reflection (P2996) and was not asked for it: compile with -std=c++26 -freflection, or define DICXX_NO_REFLECTION to get the frontend without static reflection, which reads no annotations")

    # The controls: the same application compiles and runs when the flag is given, and what says
    # the same without an annotation does when the frontend without reflection is asked for and
    # the flag is not given.
    function(dicxx_frontend_choice_control name)
        add_executable(frontend_choice_${name} fail/frontend_choice.cpp)
        target_compile_features(frontend_choice_${name} PRIVATE cxx_std_26)
        target_compile_options(frontend_choice_${name} PRIVATE -Wall -Wextra -Wpedantic -Werror ${ARGN})
        target_include_directories(frontend_choice_${name} PRIVATE ${PROJECT_SOURCE_DIR}/include)
        add_test(NAME frontend.choice.${name} COMMAND frontend_choice_${name})
    endfunction()
    dicxx_frontend_choice_control(flag_given -freflection)
    dicxx_frontend_choice_control(on_request -DDICXX_NO_REFLECTION -DANNOTATION_NONE)

    # an annotation in the frontend without reflection, asked for with the flag and without it
    set(dicxx_annotation_unread
        " is an annotation, and annotations are read with static reflection only; this is the frontend without it: ")
    function(dicxx_frontend_annotation case expect)
        string(TOLOWER ${case} name)
        dicxx_add_compile_failure_test(
            NAME frontend.choice.annotation_${name}.with_the_flag
            SOURCE ${dicxx_frontend_choice}
            FRONTEND -freflection -DDICXX_NO_REFLECTION
            DEFINITIONS ANNOTATION_${case}
            EXPECT "${expect}")
        dicxx_add_compile_failure_test(
            NAME frontend.choice.annotation_${name}.without_the_flag
            SOURCE ${dicxx_frontend_choice}
            FRONTEND -DDICXX_NO_REFLECTION
            DEFINITIONS ANNOTATION_${case}
            EXPECT "${expect}")
    endfunction()
    set(dicxx_annotation_named
        "dicxx::named${dicxx_annotation_unread}name a parameter in the member alias dicxx_inject, 'using dicxx_inject = void(Database&, dicxx::NamedParameter<Database&, \"replica\">)', or with annotate_arg where the function is bound, and an axis or a choice in the function dicxx_axis")
    dicxx_frontend_annotation(NAMED "${dicxx_annotation_named}")
    dicxx_frontend_annotation(NAMED_AXIS "${dicxx_annotation_named}")
    dicxx_frontend_annotation(INJECT
        "dicxx::inject${dicxx_annotation_unread}say which constructor to use with the member alias dicxx_inject, 'using dicxx_inject = void(Config&, Logger&)'")
    dicxx_frontend_annotation(NO_CHOICE
        "dicxx::no_choice${dicxx_annotation_unread}keep the enumerator out of the axis in the function dicxx_axis, 'return dicxx::AxisDeclaration<Repo>().no_choice(Repo::count)'")
endif()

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
dicxx_functoid_misuse(AGGREGATE_OF_ITS_BASE "misuse::AggregateOfItsBase is an aggregate with base classes")
dicxx_functoid_misuse(AGGREGATE_WITH_MEMBERS_IN_BOTH "misuse::AggregateWithMembersInBoth is an aggregate with base classes")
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
# Found by review: the documents said that a class whose parameter is taken by value and cannot be
# copied compiles once it declares the constructor. The alias changes nothing of what a parameter
# can receive.
dicxx_functoid_misuse(INJECT_A_VALUE_THAT_CANNOT_BE_COPIED
    "dicxx: a parameter of type misuse::OnlyMovable is taken by value, which copies the component, and that type cannot be copied")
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
# a constructor template that takes any argument, or an ellipsis, has no parameters to read; it is
# chosen before a constructor with as many parameters, and with fewer arguments it is not told
# from a constructor: static reflection reads the constructor beside it
set(dicxx_functoid_only_a_template
    " has a constructor that takes an argument of any type, a constructor template or one with an ellipsis, and without static reflection the constructors of such a class are not read${dicxx_functoid_explicit_forms}")
dicxx_functoid_reader_misuse(CONSTRUCTOR_TEMPLATE "dicxx: misuse::ForwardingTemplate${dicxx_functoid_only_a_template}")
dicxx_functoid_reader_misuse(TEMPLATE_BESIDE_A_CONSTRUCTOR
    "dicxx: misuse::TemplateBesideAConstructor${dicxx_functoid_only_a_template}")
# Found by review: a constructor beside a constructor template that takes any number of arguments
# was read as the template with no argument, and the file compiled.
dicxx_functoid_reader_misuse(PACK_BESIDE_A_CONSTRUCTOR "dicxx: misuse::PackBesideAConstructor${dicxx_functoid_only_a_template}")
# Found by review: of two constructors of which one ends with an ellipsis, Clang 23 read that one,
# and the file compiled. GCC counts two numbers of arguments first, and says what reflection says.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    dicxx_functoid_reader_misuse(OVERLOADED_ON_AN_ELLIPSIS "dicxx: misuse::OverloadedOnAnEllipsis${dicxx_functoid_only_a_template}")
else()
    dicxx_functoid_reader_misuse(OVERLOADED_ON_AN_ELLIPSIS
        "dicxx: misuse::OverloadedOnAnEllipsis has several constructors, or one with default arguments, and without static reflection nothing says which to use${dicxx_functoid_explicit_forms}")
endif()
dicxx_functoid_reader_misuse(RVALUE_PARAMETER_OF_A_CONSTRUCTOR
    "dicxx: a parameter of type misuse::Config&& would take a component by rvalue reference")
# The default: a class that declares nothing is not read. The message names the explicit forms,
# and last the macro that lets the library look for the constructor. Built as a user builds,
# without DICXX_CONSTRUCTOR_DETECTION; before the detection became a choice this file compiled.
dicxx_functoid_reader_misuse(CONSTRUCTOR_NOT_DECLARED
    "dicxx: misuse::OneConstructor does not say how it is constructed, and without static reflection the library reads no constructor that is not declared to it${dicxx_functoid_explicit_forms}. DICXX_CONSTRUCTOR_DETECTION, defined before the first header of the library in every translation unit, lets the library look for the constructor instead: docs/reflection.md, \"What the detection cannot see\", says what it does not find"
    WITHOUT_DETECTION)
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
# static reflection has no function to read there, and the compiler says that the pointer is null
dicxx_functoid_reader_misuse(NULL_FUNCTION "dicxx: functoid<F>() takes a function, and the pointer that it was given is null")

# the controls: the same file compiles when the use is correct, with the search for a constructor
# (DICXX_CONSTRUCTOR_DETECTION, as the suite is built) and without it, as a user builds
foreach(control IN ITEMS readers_misuse_control readers_misuse_control_without_detection)
    add_executable(functoid_${control} fail/readers_misuse.cpp)
    target_compile_definitions(functoid_${control} PRIVATE MISUSE_NONE DICXX_NO_REFLECTION)
    target_link_libraries(functoid_${control} PRIVATE dicxx::dicxx dicxx_warnings)
endforeach()
dicxx_without_detection(functoid_readers_misuse_control_without_detection)
add_test(NAME functoid.readers.misuse.control COMMAND functoid_readers_misuse_control)
add_test(NAME functoid.readers.misuse.control_without_detection COMMAND functoid_readers_misuse_control_without_detection)
