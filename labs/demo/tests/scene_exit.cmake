execute_process(COMMAND "${PROGRAM}" --scene "${SCENE}" RESULT_VARIABLE code OUTPUT_QUIET ERROR_QUIET)
if(NOT code EQUAL 2)
    message(FATAL_ERROR "Expected exit code 2 for --scene ${SCENE}, got ${code}")
endif()
