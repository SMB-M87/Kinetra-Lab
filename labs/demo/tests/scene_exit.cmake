# Runs `PROGRAM --scene SCENE` and passes when it exits with 2, the code of a scene file that is
# missing or has problems; CTest's PASS_REGULAR_EXPRESSION alone ignores the exit code.
execute_process(COMMAND "${PROGRAM}" --scene "${SCENE}" RESULT_VARIABLE code OUTPUT_QUIET ERROR_QUIET)
if(NOT code EQUAL 2)
    message(FATAL_ERROR "Expected exit code 2 for --scene ${SCENE}, got ${code}")
endif()
