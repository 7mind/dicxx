# With AddressSanitizer, a read of a component after its locator was closed stops the program: the
# sanitizer has been told that the bytes hold nothing any more.
if(DICXX_SANITIZE)
    add_executable(use_after_close ${CMAKE_CURRENT_LIST_DIR}/fail/use_after_close.cpp)
    target_link_libraries(use_after_close PRIVATE dicxx::dicxx dicxx_warnings)
    add_test(NAME sanitizer.use_after_close COMMAND use_after_close)
    set_tests_properties(sanitizer.use_after_close PROPERTIES
        PASS_REGULAR_EXPRESSION "before close: 8080.*AddressSanitizer: use-after-poison")
endif()
