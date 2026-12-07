# What the library refuses at compile time in the definition, in the use and in the verification of
# a subcontext, and the words it uses.
function(dicxx_subcontext_misuse name case expect)
    dicxx_add_compile_failure_test(
        NAME subcontext.misuse.${name}
        SOURCE ${PROJECT_SOURCE_DIR}/tests/core/fail/subcontext_misuse.cpp
        DEFINITIONS MISUSE_${case}
        EXPECT "${expect}")
endfunction()

dicxx_subcontext_misuse(extractor_of_another_type EXTRACTOR_OF_ANOTHER_TYPE
    "a provider that produces std::string cannot make the component int")
dicxx_subcontext_misuse(extractor_that_is_no_function EXTRACTOR_THAT_IS_NO_FUNCTION
    "a functoid is made from a function, a closure or a function object; int is none of them")
dicxx_subcontext_misuse(run_returns_what_cannot_be_moved RUN_RETURNS_WHAT_CANNOT_BE_MOVED
    "a function that is run with components returns nothing or a value that can be moved")
# OPEN: the same words are meant for a function that returns a reference, and the compiler does not
# print them; see the case in fail/subcontext_misuse.cpp.
# dicxx_subcontext_misuse(run_returns_a_reference RUN_RETURNS_A_REFERENCE
#     "a function that is run with components returns nothing or a value that can be moved")
# a module whose subcontext lacks a binding fails its static assertion with the report
dicxx_subcontext_misuse(unverified_issue UNVERIFIED "missing binding: fixtures::Arg")
dicxx_subcontext_misuse(unverified_path UNVERIFIED
    "path: dicxx::Subcontext<int> -> fixtures::LocalService -> fixtures::Arg")

# the control: the same file compiles when the use is correct
add_executable(subcontext_misuse_control ${PROJECT_SOURCE_DIR}/tests/core/fail/subcontext_misuse.cpp)
target_compile_definitions(subcontext_misuse_control PRIVATE MISUSE_NONE)
target_link_libraries(subcontext_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
target_include_directories(subcontext_misuse_control PRIVATE ${PROJECT_SOURCE_DIR}/tests)
add_test(NAME subcontext.misuse.control COMMAND subcontext_misuse_control)
