dicxx_add_example_test(example_shop_test shop_test.cpp)

# main.cpp prints with std::println, as the quickstart does: the program and the tests of what it
# prints are absent with a standard library that has none (../CMakeLists.txt).
if(DICXX_STANDARD_LIBRARY_HAS_PRINT)
    dicxx_add_example(shop main.cpp)
    # What the program prints has the names of two closures in it, which the compilers write
    # differently: "shop::logging()::<lambda(std::ostream&)>" and "(lambda at
    # examples/shop/module.hpp:98:39)". It also has the name of a stream, which Clang writes as
    # the standard library declares it: "std::basic_ostream<char>" with that of GCC,
    # "std::ostream" with that of LLVM. There is one recorded output for each.
    if(DICXX_STANDARD_LIBRARY_IS_LIBCXX)
        set(dicxx_shop_output ${CMAKE_CURRENT_SOURCE_DIR}/output.clang-libcxx.txt)
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(dicxx_shop_output ${CMAKE_CURRENT_SOURCE_DIR}/output.clang.txt)
    else()
        set(dicxx_shop_output ${CMAKE_CURRENT_SOURCE_DIR}/output.txt)
    endif()
    add_test(NAME example.shop.output
        COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:example_shop>
                -DEXPECTED=${dicxx_shop_output}
                -P ${PROJECT_SOURCE_DIR}/cmake/CompareOutput.cmake)

    # The command line chooses the assembly when the program starts: production in a directory of
    # its own, charged through the payment service that the program plays itself; a choice that
    # the axis does not have; an activation under which a decision stays open.
    add_test(NAME example.shop.production COMMAND example_shop "repo:prod world:real scene:managed")
    set_tests_properties(example.shop.production PROPERTIES PASS_REGULAR_EXPRESSION
        "plan for shop::Server under the activation repo:prod, scene:managed, world:real.*order=o-1 payment=pay-alice-100.*data directory removed")
    add_test(NAME example.shop.unknown_choice COMMAND example_shop "repo:nope")
    set_tests_properties(example.shop.unknown_choice PROPERTIES PASS_REGULAR_EXPRESSION
        "unknown choice \"nope\" of the axis \"repo\": its choices are prod, dummy")
    add_test(NAME example.shop.open_decision COMMAND example_shop "repo:prod")
    set_tests_properties(example.shop.open_decision PROPERTIES PASS_REGULAR_EXPRESSION
        "planning failed under the activation repo:prod.*conflicting bindings: shop::DataDir")
endif()

# The shop as a role application: one program with several entrypoints, after launcher.go of Gore.
# http.hpp is the HTTP that the role :api and the payment gateway of the real world speak.
#
# Built without DICXX_CONSTRUCTOR_DETECTION, as every example is, the program and its test below
# also hold the library to its own rule: the launcher constructs the bundled roles :help,
# :all-tasks and :all-roles, classes of include/dicxx/roles/bundled.hpp, and without static
# reflection it reads no constructor that is not declared to it, also not of its own classes.
dicxx_add_example(shop_launcher launcher.cpp)
# The check of every role under every activation, in a static_assert of launcher.hpp, takes
# 950,000 steps of constant evaluation with Clang 23.1.5, of the 1,048,576 that Clang allows
# unless it is told otherwise, and 1,280,000 with the standard library of LLVM. The two programs
# that include the header get four times the default, so that a small change of the application
# does not stop its build.
dicxx_constexpr_steps(example_shop_launcher 4194304)

# the launcher inside the process of a test, and its help text as recorded in launcher_help.txt
dicxx_add_example_test(example_shop_launcher_test launcher_test.cpp)
dicxx_constexpr_steps(example_shop_launcher_test 4194304)
target_compile_definitions(example_shop_launcher_test PRIVATE
    DICXX_SHOP_LAUNCHER_HELP="${CMAKE_CURRENT_SOURCE_DIR}/launcher_help.txt")

# the program as a user runs it: its output, its exit status, and SIGINT and SIGTERM
dicxx_add_example_test(example_shop_launcher_process_test launcher_process_test.cpp)
add_dependencies(example_shop_launcher_process_test example_shop_launcher)
target_compile_definitions(example_shop_launcher_process_test PRIVATE
    DICXX_SHOP_LAUNCHER="$<TARGET_FILE:example_shop_launcher>")
