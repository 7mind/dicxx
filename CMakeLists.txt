cmake_minimum_required(VERSION 3.28)

project(dicxx VERSION 0.1.0 DESCRIPTION "distage for C++26" LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
# nothing here is a named module; without this CMake scans every source for module dependencies
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# The library is header-only and needs C++26. It reads the declarations of an application by
# static reflection where the compiler has it: GCC 16 or later with -freflection, which this
# target passes. A compiler that has no reflection, and DICXX_NO_REFLECTION, get the frontend
# without reflection (include/dicxx/detail/config.hpp). docs/upstream-reference.md lists the
# language facilities and their status.
add_library(dicxx INTERFACE)
add_library(dicxx::dicxx ALIAS dicxx)
target_include_directories(dicxx INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(dicxx INTERFACE cxx_std_26)

option(DICXX_NO_REFLECTION "Use the frontend without static reflection, also with a compiler that has reflection" OFF)

# dicxx_check_cxx26(<variable> <flags> <source>): whether the source compiles as C++26 with the
# flags. The standard is set here for the check alone: the targets ask for it as a feature.
include(CheckCXXSourceCompiles)
function(dicxx_check_cxx26 variable flags source)
    set(CMAKE_CXX_STANDARD 26)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_REQUIRED_FLAGS "${flags}")
    check_cxx_source_compiles("${source}" ${variable})
endfunction()

# Whether -freflection gives static reflection is asked of the compiler, not of the flag: Clang 23
# accepts the flag and has no reflection behind it.
dicxx_check_cxx26(DICXX_COMPILER_HAS_REFLECTION "-freflection" "
#include <version>
#if !defined(__cpp_impl_reflection) || __cpp_impl_reflection < 202506L
#error \"no static reflection\"
#endif
int main() { return 0; }
")

# DICXX_FRONTEND_FLAGS is what the choice of the frontend adds to every compilation, also to
# those that the tests run by hand. DICXX_REFLECTION says which frontend that makes.
set(DICXX_FRONTEND_FLAGS "")
if(DICXX_COMPILER_HAS_REFLECTION)
    list(APPEND DICXX_FRONTEND_FLAGS -freflection)
endif()
if(DICXX_NO_REFLECTION)
    list(APPEND DICXX_FRONTEND_FLAGS -DDICXX_NO_REFLECTION)
endif()
if(DICXX_COMPILER_HAS_REFLECTION AND NOT DICXX_NO_REFLECTION)
    set(DICXX_REFLECTION ON)
    message(STATUS "dicxx: the frontend with static reflection")
else()
    set(DICXX_REFLECTION OFF)
    message(STATUS "dicxx: the frontend without static reflection")
endif()
target_compile_options(dicxx INTERFACE ${DICXX_FRONTEND_FLAGS})

# Without static reflection a class says how it is constructed (dicxx_inject), or the binding says
# it. DICXX_CONSTRUCTOR_DETECTION lets the library look for the constructor of a class that says
# nothing, which can differ from what reflection reads: docs/reflection.md, "What the detection
# cannot see". The macro must be the same in every translation unit of a program, so the target
# passes it. With static reflection it changes nothing.
option(DICXX_CONSTRUCTOR_DETECTION "Without static reflection, look for the constructor of a class that declares none" OFF)
if(DICXX_CONSTRUCTOR_DETECTION)
    target_compile_definitions(dicxx INTERFACE DICXX_CONSTRUCTOR_DETECTION)
endif()

option(DICXX_BUILD_TESTS "Build the compile probes, the tests and the examples" ${PROJECT_IS_TOP_LEVEL})
option(DICXX_SANITIZE "Build tests with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(DICXX_TSAN "Build tests with ThreadSanitizer" OFF)
if(DICXX_SANITIZE AND DICXX_TSAN)
    message(FATAL_ERROR "AddressSanitizer and ThreadSanitizer cannot be combined: choose DICXX_SANITIZE or DICXX_TSAN")
endif()

if(DICXX_BUILD_TESTS)
    if(DICXX_CONSTRUCTOR_DETECTION)
        # the option would give the macro to the tests of what a user has without it
        message(FATAL_ERROR "dicxx: the tests set DICXX_CONSTRUCTOR_DETECTION themselves, per target (cmake/DicxxTesting.cmake), and some test what a user has without it: build them without the option DICXX_CONSTRUCTOR_DETECTION")
    endif()
    include(cmake/DicxxStandardLibrary.cmake)
    include(cmake/DicxxTesting.cmake)
    enable_testing()
    add_subdirectory(probes)
    add_subdirectory(tests)
    add_subdirectory(examples)
endif()
add_subdirectory(benchmarks)  # empty unless DICXX_BUILD_BENCHMARKS is set: the option is declared there, OFF

include(GNUInstallDirs)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
