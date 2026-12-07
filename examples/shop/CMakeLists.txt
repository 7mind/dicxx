dicxx_add_example(shop main.cpp)
add_test(NAME example.shop.output
    COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:example_shop>
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/output.txt
            -P ${PROJECT_SOURCE_DIR}/cmake/CompareOutput.cmake)

dicxx_add_test(example_shop_test shop_test.cpp)
