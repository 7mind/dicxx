# The tests of dicxx::roles: Gore's tests of its package roles, ported, and what C++ adds: the
# check inside a static_assert, the main function with its signals, and the code of docs/roles.md.

# the launcher: roles_test.go
dicxx_add_test(test_roles roles_test.cpp)

# the check: check_test.go and example_check_test.go
dicxx_add_test(test_roles_check check_test.cpp)

# roles::main, the exit status and the signals
dicxx_add_test(test_roles_main main_test.cpp)

# What writes a line of the log as a whole where the standard library has no std::osyncstream. The
# replacement is the same code for every standard library: its test is compiled and run under
# every preset, also where the library writes through std::osyncstream.
dicxx_add_test(test_roles_whole_write whole_write_test.cpp)
# The standard library of LLVM has a std::osyncstream when it is asked for what it calls
# experimental, and the library does not write through that one (probes/synced_flush.cpp): the
# same test once more with the flag, where the library must do what it does without.
if(DICXX_STANDARD_LIBRARY_IS_LIBCXX)
    dicxx_add_test(test_roles_whole_write_experimental whole_write_test.cpp)
    dicxx_experimental_library(test_roles_whole_write_experimental)
endif()

# docs/roles.md: the files of doc/ are the code that the document shows. They are compiled into a
# test and into a program, and the document must quote each of them word for word.
dicxx_add_test(test_roles_docs docs_test.cpp)
add_executable(roles_doc_shop doc/program.cpp)
target_link_libraries(roles_doc_shop PRIVATE dicxx::dicxx dicxx_warnings)
# The document shows what a user writes for either frontend, so the two are built as a user
# builds, without DICXX_CONSTRUCTOR_DETECTION: a class of doc/ that the library constructs says
# with dicxx_inject which constructor receives components. The two also hold the library to its
# own rule: the launcher constructs the bundled roles :help, :all-tasks and :all-roles, classes of
# include/dicxx/roles/bundled.hpp, and without static reflection it reads no constructor that is
# not declared to it, also not of its own classes.
dicxx_without_detection(test_roles_docs roles_doc_shop)
add_test(NAME roles.doc.program COMMAND roles_doc_shop -ll error -u repo:prod :migrate 42)
set_tests_properties(roles.doc.program PROPERTIES PASS_REGULAR_EXPRESSION
    "^connect to postgres\nmigrate postgres to version 42\ndisconnect from postgres\n$")
set(roles_doc_pieces
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/components.inc
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/app.inc
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/check.inc
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/main.inc
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/launch.inc
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/report.inc
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/worker.inc)
add_test(NAME docs.roles.quotes
    COMMAND ${CMAKE_COMMAND} -DDOCUMENT=${PROJECT_SOURCE_DIR}/docs/roles.md "-DQUOTED=${roles_doc_pieces}"
            -P ${PROJECT_SOURCE_DIR}/cmake/CheckQuoted.cmake)

# A static_assert on the check of an application stops the compilation of a program with a role
# that cannot be assembled under some activation, and the compiler prints the report. The line in
# the report is the line of the binding of shop::Storage in fail/unassemblable_role.cpp.
dicxx_failed_assertion(dicxx_failed_wiring "wiring.ok")
dicxx_add_compile_failure_test(
    NAME roles.check_static.unassemblable_role
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/fail/unassemblable_role.cpp
    EXPECT "${dicxx_failed_wiring}verification failed: 1 failure, 0 unused bindings

missing binding: shop::Dsn
    path: shop::Migrate -> shop::Storage -> shop::Dsn
    needed by:
        make shop::Storage {repo:prod} := shop::Postgres(shop::Dsn) -> shop::Postgres (fail/unassemblable_role.cpp:47)
    under: repo:prod
    counterexample: repo:prod")

# the control: with the choice of the hole excluded, the same file compiles and its check passes
add_executable(roles_check_static_control fail/unassemblable_role.cpp)
target_link_libraries(roles_check_static_control PRIVATE dicxx::dicxx dicxx_warnings)
target_compile_definitions(roles_check_static_control PRIVATE ROLES_CHECK_EXCLUDES_THE_HOLE)
add_test(NAME roles.check_static.control COMMAND roles_check_static_control)

# A role is declared as what its class is: the compiler refuses a task that is declared as a
# service, a service that is declared as a task, and a class without a start, in the words of the
# library.
dicxx_add_compile_failure_test(
    NAME roles.misuse.task_as_service
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/fail/role_misuse.cpp
    DEFINITIONS MISUSE_TASK_AS_SERVICE
    EXPECT "dicxx: roles::service<T> needs a class T with a member function start(const dicxx::cli::EntrypointArgs&) that returns what stops the service")
dicxx_add_compile_failure_test(
    NAME roles.misuse.service_as_task
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/fail/role_misuse.cpp
    DEFINITIONS MISUSE_SERVICE_AS_TASK
    EXPECT "dicxx: roles::task<T> needs a class T with a member function start(const dicxx::cli::EntrypointArgs&) that returns nothing or a std::expected<void, E>")
dicxx_add_compile_failure_test(
    NAME roles.misuse.nothing_to_start
    SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/fail/role_misuse.cpp
    DEFINITIONS MISUSE_NOTHING_TO_START
    EXPECT "dicxx: roles::task<T> needs a class T with a member function start(const dicxx::cli::EntrypointArgs&) that returns nothing or a std::expected<void, E>")
add_executable(roles_misuse_control fail/role_misuse.cpp)
target_link_libraries(roles_misuse_control PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME roles.misuse.control COMMAND roles_misuse_control)
