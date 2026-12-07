dicxx_add_test(test_type_id type_id_test.cpp)
dicxx_add_test(test_functoid_extraction extraction_test.cpp)
dicxx_add_test(test_functoid_combinators combinators_test.cpp)
dicxx_add_test(test_functoid_compile_time compile_time_test.cpp)
dicxx_add_test(test_functoid_explicit_signature explicit_signature_test.cpp)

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
dicxx_functoid_misuse(SEVERAL_CONSTRUCTORS "misuse::TwoConstructors has several constructors: annotate the one to use")
dicxx_functoid_misuse(SEVERAL_MARKED "misuse::TwoMarked has several constructors annotated with")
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
dicxx_functoid_misuse(AMBIGUOUS_CONSTRUCTOR_CALL "is ambiguous")

# the control: the same file compiles when the use is correct
add_executable(functoid_misuse_control fail/misuse.cpp)
target_compile_definitions(functoid_misuse_control PRIVATE MISUSE_NONE)
target_link_libraries(functoid_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME functoid.misuse.control COMMAND functoid_misuse_control)
