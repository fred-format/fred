# Runs the example of the README and compares its output.
execute_process(COMMAND "${EXAMPLE}" OUTPUT_VARIABLE OUTPUT RESULT_VARIABLE RESULT)
file(READ "${EXPECTED}" EXPECTED_TEXT)
string(REPLACE "\r" "" OUTPUT "${OUTPUT}")
if(NOT RESULT EQUAL 0 OR NOT OUTPUT STREQUAL EXPECTED_TEXT)
    message(FATAL_ERROR "exit: ${RESULT}\noutput:\n${OUTPUT}\nexpected:\n${EXPECTED_TEXT}")
endif()
