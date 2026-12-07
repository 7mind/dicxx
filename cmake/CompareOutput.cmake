# Runs PROGRAM and fails unless it prints what the file EXPECTED says.
#
#     cmake -DPROGRAM=<executable> -DEXPECTED=<file> -P CompareOutput.cmake
execute_process(COMMAND ${PROGRAM} OUTPUT_VARIABLE printed RESULT_VARIABLE status)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "${PROGRAM} ended with status ${status}")
endif()
file(READ ${EXPECTED} expected)
if(NOT printed STREQUAL expected)
    message(FATAL_ERROR "${PROGRAM} prints\n${printed}\n${EXPECTED} says\n${expected}")
endif()
