# Every *_test.cpp of this directory is a test program of its own. What a group of tests needs
# beyond that (compile-failure tests, data files) is in a *.cmake file beside them.
file(GLOB dicxx_core_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
foreach(source IN LISTS dicxx_core_tests)
    get_filename_component(name ${source} NAME_WE)
    dicxx_add_test(test_core_${name} ${source})
endforeach()

# static_verify_test.cpp has the compiler verify a module of sixty layers. Its largest constant
# evaluation takes 1,750,000 steps of Clang 23.1.5 (the file compiles with that limit and not with
# 1,718,750; docs/compiler-support.md).
dicxx_constexpr_steps(test_core_static_verify_test 4194304)

# The tests of the frontend without static reflection: it is the same code for every compiler, so
# they are compiled with DICXX_NO_REFLECTION by a compiler that has reflection too, and run under
# every preset.
foreach(name IN ITEMS enumerators_test no_reflection_test static_capacity_test without_detection_test)
    target_compile_definitions(test_core_${name} PRIVATE DICXX_NO_REFLECTION)
endforeach()
# What a user of that frontend has by default: no constructor is looked for, and a class says how
# it is constructed. without_detection_test.cpp is an application that is written so, and
# portable_test.cpp is the code that docs/api.md and README.md show as what both frontends
# compile; a reader of the documents builds it without a macro. The rest of the suite is built with
# DICXX_CONSTRUCTOR_DETECTION (cmake/DicxxTesting.cmake).
dicxx_without_detection(test_core_without_detection_test test_core_portable_test)
# what the compiler keeps without static storage, with capacities that an ordinary report and an
# ordinary plan exceed
target_compile_definitions(test_core_static_capacity_test PRIVATE
    DICXX_STATIC_REPORT_CAPACITY=256 DICXX_STATIC_PLAN_CAPACITY=96)
# the enumerators once more, looked for among other values than the default ones
dicxx_add_test(test_core_enumerators_wide_range enumerators_test.cpp)
target_compile_definitions(test_core_enumerators_wide_range PRIVATE
    DICXX_NO_REFLECTION DICXX_TEST_WIDE_RANGE DICXX_ENUMERATOR_MIN=-200 DICXX_ENUMERATOR_MAX=300)

file(GLOB dicxx_core_fragments CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cmake)
foreach(fragment IN LISTS dicxx_core_fragments)
    include(${fragment})
endforeach()
