# The benchmark programs. They are built only on request and are never run by ctest; README.md
# says what they measure and how to run them.
option(DICXX_BUILD_BENCHMARKS "Build the benchmark programs of benchmarks/" OFF)
if(NOT DICXX_BUILD_BENCHMARKS)
    return()
endif()

# the benchmarks are built with the warnings of the tests, also when the tests are not built
if(NOT TARGET dicxx_warnings)
    include(${PROJECT_SOURCE_DIR}/cmake/DicxxTesting.cmake)
endif()
find_program(DICXX_SH sh REQUIRED)

function(dicxx_add_benchmark name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE dicxx::dicxx dicxx_warnings)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

dicxx_add_benchmark(benchmark_functoid functoid.cpp)
dicxx_add_benchmark(benchmark_axes axes.cpp)

# GCC stops a constant evaluation after 2^25 operations unless it is told otherwise. Planning the
# application of 1000 components during constant evaluation needed 2^29 when it was measured
# (README.md); the limit here is twice that. compile_time.sh finds what an application needs.
set(DICXX_BENCHMARK_CONSTEXPR_OPERATIONS 1073741824)

# dicxx_add_runtime_benchmark(<components> <parts>): runtime.cpp for an application of that many
# components, which generate.sh writes. The module is built in <parts> translation units, so that
# a large application compiles in parallel.
function(dicxx_add_runtime_benchmark components parts)
    set(directory ${CMAKE_CURRENT_BINARY_DIR}/application_${components})
    set(generated ${directory}/graph.hpp ${directory}/module.hpp ${directory}/module.cpp)
    set(sources ${directory}/module.cpp)
    math(EXPR last_part "${parts} - 1")
    foreach(part RANGE ${last_part})
        list(APPEND generated ${directory}/part_${part}.hpp ${directory}/part_${part}.cpp)
        list(APPEND sources ${directory}/part_${part}.cpp)
    endforeach()
    add_custom_command(
        OUTPUT ${generated}
        COMMAND ${DICXX_SH} ${CMAKE_CURRENT_SOURCE_DIR}/generate.sh runtime ${directory} ${components} ${parts}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/generate.sh
        COMMENT "Generating an application of ${components} components"
        VERBATIM)
    dicxx_add_benchmark(benchmark_runtime_${components} runtime.cpp ${sources} ${generated})
    target_include_directories(benchmark_runtime_${components} PRIVATE ${directory})
    set_source_files_properties(${directory}/module.cpp PROPERTIES
        COMPILE_OPTIONS -fconstexpr-ops-limit=${DICXX_BENCHMARK_CONSTEXPR_OPERATIONS})
endfunction()

dicxx_add_runtime_benchmark(10 1)
dicxx_add_runtime_benchmark(100 1)
dicxx_add_runtime_benchmark(1000 10)
