cmake_minimum_required(VERSION 3.28)

project(dicxx VERSION 0.1.0 DESCRIPTION "distage for C++26" LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
# nothing here is a named module; without this CMake scans every source for module dependencies
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# The library is header-only. It needs C++26 with static reflection: GCC 16 or later with
# -freflection. docs/upstream-reference.md lists the language facilities and their status.
add_library(dicxx INTERFACE)
add_library(dicxx::dicxx ALIAS dicxx)
target_include_directories(dicxx INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(dicxx INTERFACE cxx_std_26)
target_compile_options(dicxx INTERFACE -freflection)

option(DICXX_BUILD_TESTS "Build the compile probes, the tests and the examples" ${PROJECT_IS_TOP_LEVEL})
option(DICXX_SANITIZE "Build tests with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(DICXX_TSAN "Build tests with ThreadSanitizer" OFF)
if(DICXX_SANITIZE AND DICXX_TSAN)
    message(FATAL_ERROR "AddressSanitizer and ThreadSanitizer cannot be combined: choose DICXX_SANITIZE or DICXX_TSAN")
endif()

if(DICXX_BUILD_TESTS)
    include(cmake/DicxxTesting.cmake)
    enable_testing()
    add_subdirectory(probes)
    add_subdirectory(tests)
    add_subdirectory(examples)
endif()
add_subdirectory(benchmarks)  # empty unless DICXX_BUILD_BENCHMARKS is set: the option is declared there, OFF

include(GNUInstallDirs)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
