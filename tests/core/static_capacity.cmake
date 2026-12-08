# What the compiler prints when a report or a plan does not fit where the frontend without static
# reflection keeps it: in the StaticReport and in the StaticPlan themselves. The cases are compiled
# with DICXX_NO_REFLECTION by every compiler, and with capacities that they exceed.
function(dicxx_core_static_capacity name case expect)
    dicxx_add_compile_failure_test(
        NAME core.static_capacity.${name}
        SOURCE ${CMAKE_CURRENT_LIST_DIR}/fail/static_capacity.cpp
        DEFINITIONS CAPACITY_${case} DICXX_NO_REFLECTION ${ARGN}
        EXPECT "${expect}")
endfunction()

# a report of 312 characters in a text of 256: the start of the report is printed, and after it
# the line that says how much there was
dicxx_failed_assertion(dicxx_failed_wiring "wiring.ok")
dicxx_core_static_capacity(report_start REPORT
    "${dicxx_failed_wiring}verification failed: 1 failure, 0 unused bindings

missing binding: app::Config
    path: app::Server -> app::Database -> app::Config"
    DICXX_STATIC_REPORT_CAPACITY=256)
dicxx_core_static_capacity(report_cut REPORT
    "[...] the report is cut: it has 312 characters, and DICXX_STATIC_REPORT_CAPACITY is 256"
    DICXX_STATIC_REPORT_CAPACITY=256)

# a plan that needs 114 numbers in tables of 96
dicxx_failed_assertion(dicxx_failed_plan "production.ok()")
dicxx_core_static_capacity(plan PLAN
    "${dicxx_failed_plan}the plan does not fit a StaticPlan: it needs 114 numbers, 33 types and 0 characters of names, and DICXX_STATIC_PLAN_CAPACITY is 96 of each (choices of the activation: 1, of at most 64). Without static reflection a StaticPlan keeps its tables in itself: define DICXX_STATIC_PLAN_CAPACITY to a larger number, or plan when the program runs"
    DICXX_STATIC_PLAN_CAPACITY=96)

# the control: with the tables of the default capacity the same plan is made, and the file compiles
add_executable(core_static_capacity_control ${CMAKE_CURRENT_LIST_DIR}/fail/static_capacity.cpp)
target_compile_definitions(core_static_capacity_control PRIVATE CAPACITY_PLAN DICXX_NO_REFLECTION)
target_link_libraries(core_static_capacity_control PRIVATE dicxx::dicxx dicxx_warnings)
add_test(NAME core.static_capacity.control COMMAND core_static_capacity_control)
