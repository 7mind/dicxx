# One program per language facility that the library relies on. A probe that does not compile or
# does not exit with 0 says which facility the compiler lacks; the list is in
# docs/upstream-reference.md.
#
# A probe is about the compiler, not about the frontend that the library uses with it: the probes
# of static reflection run with every compiler that has it, also where DICXX_NO_REFLECTION sets it
# aside, and are absent with a compiler that has none (Clang 23).
function(dicxx_add_probe probe)
    add_executable(probe_${probe} ${probe}.cpp)
    target_link_libraries(probe_${probe} PRIVATE dicxx::dicxx dicxx_warnings)
    add_test(NAME probe.${probe} COMMAND probe_${probe})
endfunction()

# What GCC accepts about addresses of static objects depends on -fsanitize=undefined; Clang
# accepts their comparison during constant evaluation with and without it.
if(DICXX_SANITIZE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(dicxx_addresses_compare "no")
else()
    set(dicxx_addresses_compare "yes")
endif()

# ---- static reflection (P2996, P3096, P3394, P1306, P3491) ----
if(DICXX_COMPILER_HAS_REFLECTION)
    foreach(probe basic_reflection function_parameters constructors annotations parameter_annotations
                  expansion_statements static_storage static_assert_message)
        dicxx_add_probe(${probe})
    endforeach()

    # The library is written for the stricter answer of GCC. When this test fails the compiler has
    # changed its mind.
    dicxx_add_probe(static_addresses)
    set_tests_properties(probe.static_addresses PROPERTIES PASS_REGULAR_EXPRESSION
        "compare during constant evaluation: ${dicxx_addresses_compare}\n.*not to be null during constant evaluation: ${dicxx_addresses_compare}")

    # the failing assertion must show the text that was computed at compile time
    dicxx_add_compile_failure_test(
        NAME probe.static_assert_message.text
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/static_assert_message.cpp
        DEFINITIONS DICXX_PROBE_FAIL
        EXPECT "static assertion failed: missing binding: key1; missing binding: key2; "
    )
endif()

# ---- constant evaluation, with exceptions that are thrown and caught in it (P3068) ----
# Clang 23 has no P3068: the probe is absent there, and the library compares addresses instead.
dicxx_check_cxx26(DICXX_COMPILER_HAS_CONSTEXPR_EXCEPTIONS "" "
#if !defined(__cpp_constexpr_exceptions) || __cpp_constexpr_exceptions < 202411L
#error \"no exceptions during constant evaluation\"
#endif
int main() { return 0; }
")
if(DICXX_COMPILER_HAS_CONSTEXPR_EXCEPTIONS)
    dicxx_add_probe(constant_evaluation)
endif()

# ---- what the frontend without static reflection relies on: every compiler ----

# The feature-test macros that choose the frontend. Clang 23 accepts -freflection and announces
# neither reflection nor exceptions during constant evaluation; a compiler with reflection
# announces all three of the first lines.
dicxx_add_probe(feature_macros)
if(DICXX_COMPILER_HAS_REFLECTION)
    set(dicxx_feature_macros
        "static reflection \\(P2996\\): [0-9]+\ndefine_static_string \\(P3491\\): [0-9]+\nexceptions during constant evaluation \\(P3068\\): [0-9]+\n")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(dicxx_feature_macros
        "static reflection \\(P2996\\): none\ndefine_static_string \\(P3491\\): none\nexceptions during constant evaluation \\(P3068\\): none\n")
else()
    set(dicxx_feature_macros "static reflection \\(P2996\\): none\ndefine_static_string \\(P3491\\): none\n")
endif()
set_tests_properties(probe.feature_macros PROPERTIES PASS_REGULAR_EXPRESSION
    "${dicxx_feature_macros}.*\\(P1061\\): 2024[0-9]+\n.*\\(P2741\\): 202[3-9][0-9]+\nif consteval \\(P1938\\): 202[1-9][0-9]+\na deleted function with a reason \\(P2573\\): 202[4-9][0-9]+")
# The flag itself, given to a compiler that has nothing behind it: Clang 23 takes it for an
# argument that it does not use. Clang 21 and 22 do not know it, which was seen once, by hand.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_test(NAME probe.feature_macros.flag
        COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -freflection -fsyntax-only ${CMAKE_CURRENT_SOURCE_DIR}/feature_macros.cpp)
    set_tests_properties(probe.feature_macros.flag PROPERTIES PASS_REGULAR_EXPRESSION
        "argument unused during compilation: '-freflection';unknown argument: '-freflection'")
endif()

# The parameter types of a constructor, by arguments that convert to anything and note to what:
# the two compilers read the same, and the limits of the technique are the same for both.
dicxx_add_probe(constructor_parameters)
set_tests_properties(probe.constructor_parameters PROPERTIES PASS_REGULAR_EXPRESSION
    "is read as \\(const Config&, Log&\\): yes\n.*by value is read as a reference: yes\n.*reference to the pointer: yes\n.*const pointer is read as that: yes\n.*not const reads like the pointer: yes\n.*one constructor 1, two with different numbers 2, two with the same number 0")

# Such an argument converts for nobody but the code that constructs with it: its conversion
# functions are private. Both compilers keep a constraint and a type trait from converting it. They
# differ in whether a conversion that a constraint tried in vain leaves a note behind, and in what
# a deleted conversion does to the choice of a constructor; the library is written for both.
dicxx_add_probe(conversion_access)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(dicxx_conversion_tried "yes")
    set(dicxx_conversion_deleted "yes")
else()
    set(dicxx_conversion_tried "no")
    set(dicxx_conversion_deleted "no")
endif()
set_tests_properties(probe.conversion_access PROPERTIES PASS_REGULAR_EXPRESSION
    "in an expression of a friend: yes\nfor a type trait: no\nfor a concept of the standard library: no\n.*beside such a template is constructed: yes, yes\n.*such a template alone is constructed: no\n.*could not use is noted: with the template alone ${dicxx_conversion_tried}\n.*leaves the class constructible: ${dicxx_conversion_deleted}\n")

# The data members of an aggregate by a structured binding with a pack, and the enumerators of an
# enumeration by what the compiler prints for a value.
dicxx_add_probe(declaration_readers)
# the enumerators of a member of a class template: Clang 23 has them once the enumeration was
# looked into, which the library does before it asks
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(dicxx_member_enumerator "\\(probe::Feature<int>::Switch\\)1")
else()
    set(dicxx_member_enumerator "probe::Feature<int>::Switch::on")
endif()
set_tests_properties(probe.declaration_readers PROPERTIES PASS_REGULAR_EXPRESSION
    "members of an aggregate: 3\nan enumerator: \\[probe::Mode::prod\\]\na value that is none: \\[\\(probe::Mode\\)7\\]\nthe second enumerator of a value: \\[probe::Mode::prod\\]\nan enumerator of a member of a class template: \\[${dicxx_member_enumerator}\\]\nafter a name was looked up in the enumeration: \\[probe::Feature<char>::Switch::on\\]")

# The message of a static assertion as a value with data() and size(), and how each compiler
# begins what it prints when the assertion fails.
dicxx_add_probe(static_assert_text)
dicxx_failed_assertion(dicxx_failed_report "report.ok")
dicxx_add_compile_failure_test(
    NAME probe.static_assert_text.failed
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/static_assert_text.cpp
    DEFINITIONS PROBE_FAIL
    EXPECT "${dicxx_failed_report}the text that was computed")

# A constexpr function template that is defined after its first use: GCC accepts the constant
# expression that calls it, Clang 23 calls the function undefined.
add_test(NAME probe.constexpr_template_definition
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only ${CMAKE_CURRENT_SOURCE_DIR}/constexpr_template_definition.cpp)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set_tests_properties(probe.constexpr_template_definition PROPERTIES PASS_REGULAR_EXPRESSION
        "undefined function 'write<int>' cannot be used in a constant expression")
endif()

# Clang stops a constant evaluation after 1,048,576 steps unless -fconstexpr-steps says otherwise.
# GCC has other limits, of which docs/compiler-support.md speaks.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_test(NAME probe.constexpr_steps.default
        COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only ${CMAKE_CURRENT_SOURCE_DIR}/constexpr_steps.cpp)
    set_tests_properties(probe.constexpr_steps.default PROPERTIES PASS_REGULAR_EXPRESSION
        "constexpr evaluation hit maximum step limit")
    add_test(NAME probe.constexpr_steps.raised
        COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only -fconstexpr-steps=8000000
                ${CMAKE_CURRENT_SOURCE_DIR}/constexpr_steps.cpp)
endif()

# The identity of a type as an address, and its name as the compiler prints it. The answers
# differ between the compilers, and the library is written for both.
dicxx_add_probe(classic_identity)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(dicxx_printed_names
        "reference: \\[const probe::Server &\\]\n.*unnamed namespace: \\[probe::\\(anonymous namespace\\)::Hidden\\]\nfunction: \\[int \\(probe::Server &\\)\\]\n.*integer: \\[unsigned long\\]\nclosure: \\[const probe::\\(lambda at .*asked in the namespace of the type: \\[probe::Server\\]")
else()
    set(dicxx_printed_names
        "reference: \\[const probe::Server&\\]\n.*unnamed namespace: \\[probe::{anonymous}::Hidden\\]\nfunction: \\[int\\(probe::Server&\\)\\]\n.*integer: \\[long unsigned int\\]\nclosure: \\[const probe::<lambda\\(int\\)>\\]\nasked in the namespace of the type: \\[Server\\]")
endif()
set_tests_properties(probe.classic_identity PROPERTIES PASS_REGULAR_EXPRESSION
    "objects compare during constant evaluation: ${dicxx_addresses_compare}\n.*functions compare during constant evaluation: ${dicxx_addresses_compare}\n${dicxx_printed_names}.*\nat run time: an alias is its type: yes; types that print alike differ: yes")

# A text that a constant evaluation computed, kept as a template argument: one object for every
# text, read by the running program. The names of types stay there without static reflection.
dicxx_add_probe(text_as_template_argument)
set_tests_properties(probe.text_as_template_argument PROPERTIES PASS_REGULAR_EXPRESSION
    "read when the program runs: \\[abab\\], of 4 characters\nthe same text is the same object: yes\nanother text is another object: yes")

# An object that points into itself as a constant: both compilers accept one that its constructor
# makes, and they differ on one that a function returns. Clang 23 accepts it; GCC 16.2 refuses it,
# which is why the report of verify_static keeps its text as a value where there is no static
# storage for it, and hands out no view of it.
dicxx_add_probe(self_reference)
add_test(NAME probe.self_reference.returned
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only -DPROBE_RETURNED ${CMAKE_CURRENT_SOURCE_DIR}/self_reference.cpp)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set_tests_properties(probe.self_reference.returned PROPERTIES PASS_REGULAR_EXPRESSION "used in its own initializer")
endif()

# An annotation with a compiler that was not asked for static reflection, or has none. GCC 16.2
# accepts it without -freflection and says nothing, with every warning enabled, and it looks at the
# expression: one that names a deleted function or an undeclared name is an error. Clang 23 calls
# the annotation a syntax error. dicxx/version.hpp and dicxx/annotations.hpp are written for both.
set(dicxx_annotation_probe ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only ${DICXX_PLAIN_DIAGNOSTICS}
    ${CMAKE_CURRENT_SOURCE_DIR}/annotation_without_reflection.cpp)
if(DICXX_COMPILER_HAS_REFLECTION)
    add_test(NAME probe.annotation_without_reflection.accepted
        COMMAND ${dicxx_annotation_probe} -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME probe.annotation_without_reflection.deleted COMMAND ${dicxx_annotation_probe} -DPROBE_DELETED)
    set_tests_properties(probe.annotation_without_reflection.deleted PROPERTIES
        PASS_REGULAR_EXPRESSION "use of deleted function .*: an annotation that nothing reads")
    add_test(NAME probe.annotation_without_reflection.undeclared COMMAND ${dicxx_annotation_probe} -DPROBE_UNDECLARED)
    set_tests_properties(probe.annotation_without_reflection.undeclared PROPERTIES
        PASS_REGULAR_EXPRESSION "not_declared_anywhere.* was not declared in this scope")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_test(NAME probe.annotation_without_reflection.syntax COMMAND ${dicxx_annotation_probe})
    set_tests_properties(probe.annotation_without_reflection.syntax PROPERTIES
        PASS_REGULAR_EXPRESSION "annotation_without_reflection.cpp:[0-9]+:[0-9]+: error: expected '\\]'")
endif()

# ---- the standard library ----

# What the standard library of the build has of what the library uses, and where it differs from
# that of GCC 16, with which the library was written. The standard library of LLVM 23 has no
# std::move_only_function and announces no std::osyncstream, its std::default_delete must not
# throw, and Clang prints its streams by the names that a program writes.
dicxx_add_probe(standard_library)
# what the tests and the examples use, and the library does not: the standard library of GCC 13
# has neither, and that of GCC 14 does not format a range
if(DICXX_STANDARD_LIBRARY_BEFORE_GCC_14)
    set(dicxx_standard_library_extras "std::format of a range \\(P2286\\): none\nstd::print \\(P2093\\): none\n")
elseif(DICXX_STANDARD_LIBRARY_BEFORE_GCC_15)
    set(dicxx_standard_library_extras "std::format of a range \\(P2286\\): none\nstd::print \\(P2093\\): 202[0-9]+\n")
else()
    set(dicxx_standard_library_extras
        "std::format of a range \\(P2286\\): 202[0-9]+\nstd::print \\(P2093\\): 202[0-9]+\n")
endif()
if(DICXX_STANDARD_LIBRARY_IS_LIBCXX)
    set(dicxx_standard_library
        "standard library: LLVM [0-9]+\nstd::move_only_function \\(P0288\\): none\nstd::osyncstream \\(P0053\\): none\n${dicxx_standard_library_extras}the call of std::default_delete is declared noexcept: yes\n.*T = std::ostream\\]\\]")
else()
    set(dicxx_standard_library
        "standard library: GCC [0-9]+\nstd::move_only_function \\(P0288\\): 2021[0-9]+\nstd::osyncstream \\(P0053\\): 2018[0-9]+\n${dicxx_standard_library_extras}the call of std::default_delete is declared noexcept: no\n.*T = std::basic_ostream<char>\\]\\]")
endif()
set_tests_properties(probe.standard_library PROPERTIES PASS_REGULAR_EXPRESSION "${dicxx_standard_library}")

# The same program once more with what the standard library of LLVM calls experimental
# (dicxx_experimental_library): std::osyncstream is announced then, and std::move_only_function
# still is not.
if(DICXX_STANDARD_LIBRARY_IS_LIBCXX)
    add_executable(probe_standard_library_experimental standard_library.cpp)
    target_link_libraries(probe_standard_library_experimental PRIVATE dicxx::dicxx dicxx_warnings)
    dicxx_experimental_library(probe_standard_library_experimental)
    add_test(NAME probe.standard_library.experimental COMMAND probe_standard_library_experimental)
    set_tests_properties(probe.standard_library.experimental PROPERTIES PASS_REGULAR_EXPRESSION
        "std::move_only_function \\(P0288\\): none\nstd::osyncstream \\(P0053\\): 2018[0-9]+\n")
endif()

# std::osyncstream and a request to flush that comes before the text is handed over: the standard
# library of GCC flushes the stream when it has the text, as the standard says, and that of
# LLVM 23 does not. The library writes its log and the output of its roles in that way, so with
# the standard library of LLVM it does not use std::osyncstream, also where there is one.
dicxx_add_probe(synced_flush)
dicxx_experimental_library(probe_synced_flush)
if(DICXX_STANDARD_LIBRARY_IS_LIBCXX)
    set(dicxx_synced_flush "no")
else()
    set(dicxx_synced_flush "yes")
endif()
set_tests_properties(probe.synced_flush PROPERTIES PASS_REGULAR_EXPRESSION
    "the text reaches the buffer in one piece: yes\nthe buffer is flushed when it has the text: ${dicxx_synced_flush}\n")

# A std::string of a number of equal characters during constant evaluation: Clang 23 does not
# evaluate that constructor with the standard library of GCC 13, and every pair of a compiler and
# a standard library evaluates the same characters appended to an empty text.
add_test(NAME probe.constant_string_of_characters
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only ${CMAKE_CURRENT_SOURCE_DIR}/constant_string_of_characters.cpp)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND DICXX_STANDARD_LIBRARY_BEFORE_GCC_14)
    set_tests_properties(probe.constant_string_of_characters PROPERTIES PASS_REGULAR_EXPRESSION
        "undefined function '_M_construct' cannot be used in a constant expression")
endif()
add_test(NAME probe.constant_string_of_characters.appended
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only -DPROBE_APPENDED_ONLY
            ${CMAKE_CURRENT_SOURCE_DIR}/constant_string_of_characters.cpp)

# ---- defects of GCC 16.2 that the library works around ----
# They are asked of GCC only: a test that passes while a defect is there says nothing about
# another compiler.
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    return()
endif()

# A defect of the compiler that the library works around (dicxx::Position): with
# -fsanitize=address a std::source_location in an inline variable template does not link in two
# translation units. The first test passes while the defect is there; the second shows that the
# same program links when the place is kept as plain data.
set(dicxx_asan_probe ${CMAKE_CURRENT_SOURCE_DIR}/asan_source_location)
add_test(NAME probe.asan_source_location.defect
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsanitize=address ${dicxx_asan_probe}/one.cpp ${dicxx_asan_probe}/two.cpp
            -o ${CMAKE_CURRENT_BINARY_DIR}/asan_source_location_defect)
set_tests_properties(probe.asan_source_location.defect PROPERTIES PASS_REGULAR_EXPRESSION "defined in discarded section")
add_test(NAME probe.asan_source_location.plain_data
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsanitize=address -DPROBE_PLAIN_DATA ${dicxx_asan_probe}/one.cpp
            ${dicxx_asan_probe}/two.cpp -o ${CMAKE_CURRENT_BINARY_DIR}/asan_source_location_plain)

# Another defect of the compiler that the library avoids: a const local aggregate with a short
# std::string is refused during constant evaluation. The first test passes while the defect is
# there; the second shows the same code accepted without the const.
add_test(NAME probe.const_aggregate_string.defect
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only ${CMAKE_CURRENT_SOURCE_DIR}/const_aggregate_string.cpp)
set_tests_properties(probe.const_aggregate_string.defect PROPERTIES PASS_REGULAR_EXPRESSION "modifying a const object")
add_test(NAME probe.const_aggregate_string.without_const
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -fsyntax-only -DPROBE_WITHOUT_CONST
            ${CMAKE_CURRENT_SOURCE_DIR}/const_aggregate_string.cpp)

# A third one, which the frontend without static reflection avoids (dicxx/detail/printed.hpp): the
# length of a text that begins in the middle of an array of characters which a constant evaluation
# filled. An optimising GCC warns that the text has no end; it has one, and the program finds the
# right length. The first test passes while the defect is there; the second shows the same code
# accepted, warnings being errors, when the text begins where the array begins; the third runs the
# program, which the build makes with optimisation and without the warning.
add_test(NAME probe.constant_text_length.defect
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -O2 -Wall -c ${CMAKE_CURRENT_SOURCE_DIR}/constant_text_length.cpp
            -o ${CMAKE_CURRENT_BINARY_DIR}/constant_text_length_defect.o)
set_tests_properties(probe.constant_text_length.defect PROPERTIES
    PASS_REGULAR_EXPRESSION "argument missing terminating nul")
add_test(NAME probe.constant_text_length.from_the_start
    COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -O2 -Wall -Werror -DPROBE_FROM_THE_START -c
            ${CMAKE_CURRENT_SOURCE_DIR}/constant_text_length.cpp -o ${CMAKE_CURRENT_BINARY_DIR}/constant_text_length_plain.o)
add_executable(probe_constant_text_length constant_text_length.cpp)
target_compile_features(probe_constant_text_length PRIVATE cxx_std_26)
target_compile_options(probe_constant_text_length PRIVATE -O2 -Wno-stringop-overread)
add_test(NAME probe.constant_text_length.right_all_the_same COMMAND probe_constant_text_length)
set_tests_properties(probe.constant_text_length.right_all_the_same PROPERTIES
    PASS_REGULAR_EXPRESSION "the length of the text: 4")
