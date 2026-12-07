# Every *_test.cpp of this directory is a test program of its own. What a group of tests needs
# beyond that (compile-failure tests, data files) is in a *.cmake file beside them.
file(GLOB dicxx_core_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
foreach(source IN LISTS dicxx_core_tests)
    get_filename_component(name ${source} NAME_WE)
    dicxx_add_test(test_core_${name} ${source})
endforeach()

file(GLOB dicxx_core_fragments CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cmake)
foreach(fragment IN LISTS dicxx_core_fragments)
    include(${fragment})
endforeach()
