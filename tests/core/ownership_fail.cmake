# What the library refuses at compile time about ownership, and the words it uses. What a functoid
# alone refuses is tested in tests/functoid.
function(dicxx_ownership_misuse case expect)
    string(TOLOWER ${case} name)
    dicxx_add_compile_failure_test(
        NAME ownership.misuse.${name}
        SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/ownership_misuse.cpp
        DEFINITIONS MISUSE_${case}
        EXPECT "${expect}")
endfunction()

# a result that cannot be bound to the key, at every place where a result meets a key
set(dicxx_ownership_unrelated "a provider that produces misuse::Wheel cannot make the component misuse::Engine")
dicxx_ownership_misuse(UNRELATED_RESULT "${dicxx_ownership_unrelated}")
dicxx_ownership_misuse(UNRELATED_ELEMENT "${dicxx_ownership_unrelated}")
dicxx_ownership_misuse(UNRELATED_REPLACEMENT "${dicxx_ownership_unrelated}")
dicxx_ownership_misuse(UNRELATED_ALIAS
    "a provider that produces misuse::Diesel& cannot make the component misuse::Wheel")
dicxx_ownership_misuse(RELEASE_OF_ANOTHER_TYPE
    "from_resource takes a function that returns a value and a function that releases it")
# the function of a run returns a reference to a component, which ends with the run
dicxx_ownership_misuse(RUN_RETURNS_A_REFERENCE
    "a function that is run with components returns nothing or a value that can be moved")

# results that would have to be moved and cannot be, and a release function that every locator
# needs a copy of
dicxx_ownership_misuse(FALLIBLE_VALUE_THAT_CANNOT_BE_MOVED
    "a provider that returns a std::expected has its value moved out of it, and misuse::Pinned cannot be moved")
dicxx_ownership_misuse(RESOURCE_VALUE_THAT_CANNOT_BE_MOVED
    "from_resource moves the acquired value into its place, and misuse::Pinned cannot be moved")
dicxx_ownership_misuse(RELEASE_THAT_CANNOT_BE_COPIED
    "the release function of from_resource is copied for every locator and must be copyable")

# the control: the same file compiles when the use is correct
add_executable(ownership_misuse_control ${CMAKE_CURRENT_LIST_DIR}/fail/ownership_misuse.cpp)
target_compile_definitions(ownership_misuse_control PRIVATE MISUSE_NONE)
target_link_libraries(ownership_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME ownership.misuse.control COMMAND ownership_misuse_control)
