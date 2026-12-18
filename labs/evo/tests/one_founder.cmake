# Runs kinetra_evo with --one-founder (#945, #999): a world founded by one grazer on a sparse
# meadow. Checks that such a world, stored and loaded again, goes on as the world that was never
# stored, byte for byte: its sparse food and its lack of rescue are part of the world, not of the
# run that founded it.
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")
set(world --unschooled --one-founder --seed 1)
execute_process(COMMAND "${PROGRAM}" ${world} --seconds 2 --save-world "${TEST_DIR}/first.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nStored the world at tick 120 in ")
    message(FATAL_ERROR "The world was not stored:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/first.world" --seconds 4 --report 4
        --save-world "${TEST_DIR}/second.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The stored world did not go on:\n${output}")
endif()
# Food grows 2 pieces a second in a world of one line: at most 64 + 2 * 4 = 72 pieces after
# four more seconds, and no grazer walks in.
if(NOT output MATCHES "\n +6 +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +([0-9]+) [^\n]* +([0-9]+) +[0-9]+ +[0-9]+ +[0-9]+ +[0-9.]+ +[0-9.]+\n")
    message(FATAL_ERROR "No report at six seconds:\n${output}")
endif()
if(CMAKE_MATCH_1 GREATER 72)
    message(FATAL_ERROR "The loaded world of one line grew ${CMAKE_MATCH_1} pieces of food by six seconds, "
        "more than its 2 a second allow:\n${output}")
endif()
if(NOT CMAKE_MATCH_2 EQUAL 0)
    message(FATAL_ERROR "Grazers walked into the loaded world of one line:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" ${world} --seconds 6 --save-world "${TEST_DIR}/whole.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The whole run failed:\n${output}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/second.world" "${TEST_DIR}/whole.world"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world of one line that went on from a file differs from the one never stored")
endif()
