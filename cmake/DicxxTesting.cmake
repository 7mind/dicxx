# What the probes, the tests and the examples share.

# Warnings are errors for the code of this repository; a consumer of the library is not affected.
add_library(dicxx_warnings INTERFACE)
target_compile_options(dicxx_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)

# The suite is built with DICXX_CONSTRUCTOR_DETECTION, which a user of the frontend without
# static reflection does not have unless he asks for it. The fixtures of the suite are those of
# the frontend with reflection: their classes say nothing about their constructors, and they are
# what tests the detection. With static reflection the macro changes nothing.
#
# What tests the default is built as a user builds, without the macro: a target with the property
# DICXX_WITHOUT_DETECTION (dicxx_without_detection(<target>...)), and a compile-failure test with
# the keyword WITHOUT_DETECTION. Everything else that links dicxx_warnings gets the macro here.
target_compile_definitions(dicxx_warnings INTERFACE
    $<$<NOT:$<BOOL:$<TARGET_PROPERTY:DICXX_WITHOUT_DETECTION>>>:DICXX_CONSTRUCTOR_DETECTION>)
function(dicxx_without_detection)
    set_target_properties(${ARGN} PROPERTIES DICXX_WITHOUT_DETECTION ON)
endfunction()
if(DICXX_SANITIZE)
    target_compile_options(dicxx_warnings INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(dicxx_warnings INTERFACE -fsanitize=address,undefined)
endif()
if(DICXX_TSAN)
    target_compile_options(dicxx_warnings INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
    target_link_options(dicxx_warnings INTERFACE -fsanitize=thread)
endif()

# DICXX_PLAIN_DIAGNOSTICS makes the compiler print a diagnostic as text alone, without the source
# line, and all of its diagnostics.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(DICXX_PLAIN_DIAGNOSTICS -fno-color-diagnostics -fno-caret-diagnostics -ferror-limit=0)
    # Clang names a closure by the file it stands in, as the file was given to the compiler: with
    # the directory of this checkout. The name is in what the tests compare, so the directory is
    # taken out of it.
    target_compile_options(dicxx_warnings INTERFACE -fmacro-prefix-map=${PROJECT_SOURCE_DIR}/=)
else()
    set(DICXX_PLAIN_DIAGNOSTICS -fdiagnostics-plain-output)
endif()

# dicxx_constexpr_steps(<target> <steps>): lets Clang take that many steps in one constant
# evaluation of the target. Clang stops an evaluation after 1,048,576 steps unless
# -fconstexpr-steps says otherwise; GCC counts operations, of which it allows 33,554,432, and no
# test needs more. docs/compiler-support.md has what was measured.
function(dicxx_constexpr_steps target steps)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(${target} PRIVATE -fconstexpr-steps=${steps})
    endif()
endfunction()

# dicxx_failed_assertion(<variable> <condition>): how the compiler begins what it prints for a
# static assertion that failed, before the message of the assertion. Clang names the condition
# that did not hold; GCC does not.
function(dicxx_failed_assertion variable condition)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(${variable} "static assertion failed due to requirement '${condition}': " PARENT_SCOPE)
    else()
        set(${variable} "static assertion failed: " PARENT_SCOPE)
    endif()
endfunction()

# dicxx_add_compile_failure_test(NAME <test> SOURCE <file> EXPECT <text> [DEFINITIONS <name>...]
#                                [FRONTEND <flag>...])
#
# Adds a test that passes when compiling the file fails and the compiler prints the text: a
# diagnostic that the library promises is part of its interface. EXPECT is plain text.
#
# The file is compiled for the frontend of the build (DICXX_FRONTEND_FLAGS). A test that is about
# the choice of the frontend says with FRONTEND what the compiler is given instead; NONE is nothing.
function(dicxx_add_compile_failure_test)
    # PARSE_ARGV keeps an argument with a semicolon whole; ${ARGN} would split it into a list
    cmake_parse_arguments(PARSE_ARGV 0 ARG "WITHOUT_DETECTION" "NAME;SOURCE;EXPECT" "DEFINITIONS;FRONTEND")
    if(NOT ARG_NAME OR NOT ARG_SOURCE OR NOT ARG_EXPECT)
        message(FATAL_ERROR "dicxx_add_compile_failure_test needs NAME, SOURCE and EXPECT")
    endif()
    set(definitions "")
    if(NOT ARG_WITHOUT_DETECTION)
        # as the rest of the suite, see dicxx_warnings
        list(APPEND definitions "-DDICXX_CONSTRUCTOR_DETECTION")
    endif()
    foreach(definition IN LISTS ARG_DEFINITIONS)
        list(APPEND definitions "-D${definition}")
    endforeach()
    set(frontend ${DICXX_FRONTEND_FLAGS})
    if(DEFINED ARG_FRONTEND)
        set(frontend ${ARG_FRONTEND})
        list(REMOVE_ITEM frontend NONE)
    endif()
    add_test(NAME ${ARG_NAME}
        COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 ${frontend} -fsyntax-only ${DICXX_PLAIN_DIAGNOSTICS}
                -I${PROJECT_SOURCE_DIR}/include -I${PROJECT_SOURCE_DIR}/tests ${definitions} ${ARG_SOURCE})
    # the test passes only if the output has the text; a compilation that succeeds prints nothing
    string(REGEX REPLACE "([][+.*()^$?|\\\\{}])" "\\\\\\1" pattern "${ARG_EXPECT}")
    # the property is a list of alternatives: a semicolon would cut the text into two, each of
    # which would do
    string(REPLACE ";" "." pattern "${pattern}")
    set_tests_properties(${ARG_NAME} PROPERTIES PASS_REGULAR_EXPRESSION "${pattern}")
endfunction()

# dicxx_add_test(<name> <source>...): a test program built on tests/support/testing.hpp
function(dicxx_add_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE dicxx::dicxx dicxx_warnings)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

# dicxx_decompress(<target> <input.gz> <output>): a target that makes <output> from <input.gz>.
# Recorded corpora are stored compressed; the tests read the text.
find_program(DICXX_GZIP gzip REQUIRED)
function(dicxx_decompress target input output)
    add_custom_command(
        OUTPUT ${output}
        COMMAND sh -c "'${DICXX_GZIP}' -dc '${input}' > '${output}'"
        DEPENDS ${input}
        VERBATIM)
    add_custom_target(${target} DEPENDS ${output})
endfunction()
