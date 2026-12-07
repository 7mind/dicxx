dicxx_add_example(shop main.cpp)
add_test(NAME example.shop.output
    COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:example_shop>
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/output.txt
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
