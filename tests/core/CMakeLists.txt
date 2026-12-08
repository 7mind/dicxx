# Every *_test.cpp of this directory is a test program of its own. What a group of tests needs
# beyond that (compile-failure tests, data files) is in a *.cmake file beside them.
#
# The tests of plan_static and of verify_static, and what belongs to them, are absent where the
# library has neither (DICXX_STATIC_VERIFICATION is OFF: the frontend without static reflection).
set(dicxx_core_static_tests static_plan_test static_plan_shape_test static_verify_test)
set(dicxx_core_static_fragments static_plan_cost static_plan_fail static_verify_fail)

file(GLOB dicxx_core_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
foreach(source IN LISTS dicxx_core_tests)
    get_filename_component(name ${source} NAME_WE)
    if(NOT DICXX_STATIC_VERIFICATION AND name IN_LIST dicxx_core_static_tests)
        continue()
    endif()
    dicxx_add_test(test_core_${name} ${source})
endforeach()

# The tests of the frontend without static reflection: it is the same code for every compiler, so
# they are compiled with DICXX_NO_REFLECTION by a compiler that has reflection too, and run under
# every preset.
foreach(name IN ITEMS enumerators_test no_reflection_test)
    target_compile_definitions(test_core_${name} PRIVATE DICXX_NO_REFLECTION)
endforeach()
# the enumerators once more, looked for among other values than the default ones
dicxx_add_test(test_core_enumerators_wide_range enumerators_test.cpp)
target_compile_definitions(test_core_enumerators_wide_range PRIVATE
    DICXX_NO_REFLECTION DICXX_TEST_WIDE_RANGE DICXX_ENUMERATOR_MIN=-200 DICXX_ENUMERATOR_MAX=300)

file(GLOB dicxx_core_fragments CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cmake)
foreach(fragment IN LISTS dicxx_core_fragments)
    get_filename_component(name ${fragment} NAME_WE)
    if(NOT DICXX_STATIC_VERIFICATION AND name IN_LIST dicxx_core_static_fragments)
        continue()
    endif()
    include(${fragment})
endforeach()
