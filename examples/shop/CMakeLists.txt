dicxx_add_example(shop main.cpp)
# What the program prints has the names of two closures in it, which the compilers write
# differently: "shop::logging()::<lambda(std::ostream&)>" and "(lambda at
# examples/shop/module.hpp:100:39)". There is one recorded output for each.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(dicxx_shop_output ${CMAKE_CURRENT_SOURCE_DIR}/output.clang.txt)
else()
    set(dicxx_shop_output ${CMAKE_CURRENT_SOURCE_DIR}/output.txt)
endif()
add_test(NAME example.shop.output
    COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:example_shop>
            -DEXPECTED=${dicxx_shop_output}
            -P ${PROJECT_SOURCE_DIR}/cmake/CompareOutput.cmake)

dicxx_add_test(example_shop_test shop_test.cpp)

# The command line chooses the assembly when the program starts: production in a directory of its
# own, charged through the payment service that the program plays itself; a choice that the axis
# does not have; an activation under which a decision stays open.
add_test(NAME example.shop.production COMMAND example_shop "repo:prod world:real scene:managed")
set_tests_properties(example.shop.production PROPERTIES PASS_REGULAR_EXPRESSION
    "plan for shop::Server under the activation repo:prod, scene:managed, world:real.*order=o-1 payment=pay-alice-100.*data directory removed")
add_test(NAME example.shop.unknown_choice COMMAND example_shop "repo:nope")
set_tests_properties(example.shop.unknown_choice PROPERTIES PASS_REGULAR_EXPRESSION
    "unknown choice \"nope\" of the axis \"repo\": its choices are prod, dummy")
add_test(NAME example.shop.open_decision COMMAND example_shop "repo:prod")
set_tests_properties(example.shop.open_decision PROPERTIES PASS_REGULAR_EXPRESSION
    "planning failed under the activation repo:prod.*conflicting bindings: shop::DataDir")

# The shop as a role application: one program with several entrypoints, after launcher.go of Gore.
# http.hpp is the HTTP that the role :api and the payment gateway of the real world speak.
dicxx_add_example(shop_launcher launcher.cpp)

# the launcher inside the process of a test, and its help text as recorded in launcher_help.txt
dicxx_add_test(example_shop_launcher_test launcher_test.cpp)
target_compile_definitions(example_shop_launcher_test PRIVATE
    DICXX_SHOP_LAUNCHER_HELP="${CMAKE_CURRENT_SOURCE_DIR}/launcher_help.txt")

# the program as a user runs it: its output, its exit status, and SIGINT and SIGTERM
dicxx_add_test(example_shop_launcher_process_test launcher_process_test.cpp)
add_dependencies(example_shop_launcher_process_test example_shop_launcher)
target_compile_definitions(example_shop_launcher_process_test PRIVATE
    DICXX_SHOP_LAUNCHER="$<TARGET_FILE:example_shop_launcher>")
