if(NOT DEFINED EXECUTABLE OR NOT DEFINED EXPECTED_OUTPUT)
    message(FATAL_ERROR "EXECUTABLE and EXPECTED_OUTPUT are required")
endif()

execute_process(COMMAND "${EXECUTABLE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE actual
    ERROR_VARIABLE error)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Example failed (${result}).\nstdout:\n${actual}\nstderr:\n${error}")
endif()

# Ignore final line endings, but preserve all other whitespace.
string(REGEX REPLACE "[\r\n]+$" "" actual "${actual}")
if(NOT "${actual}" STREQUAL "${EXPECTED_OUTPUT}")
    message(FATAL_ERROR "Expected: ${EXPECTED_OUTPUT}\nActual: ${actual}\nstderr:\n${error}")
endif()
message("${actual}")
