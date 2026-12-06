# Runs kinetra_evo: a run that stores its world, a second run that loads it, goes on and stores
# it again, and one run of the whole time. Checks that the world that went on from the file is
# the world that was never stored, byte for byte, and what the program says and refuses.
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")
set(world --unschooled --habitat open --settle --seed 3)
execute_process(COMMAND "${PROGRAM}" ${world} --seconds 20 --save-world "${TEST_DIR}/first.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nStored the world at tick 1200 in ")
    message(FATAL_ERROR "The world was not stored:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/first.world" --seconds 10 --report 10
        --save-world "${TEST_DIR}/second.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "^Loaded the open world of seed 3 at tick 1200 with [0-9]+ creatures from "
        OR NOT output MATCHES "\n +20 +[0-9]+ [^\n]+\n +30 +[0-9]+ "
        OR NOT output MATCHES "\nStored the world at tick 1800 in ")
    message(FATAL_ERROR "The stored world did not go on:\n${output}")
endif()
if(output MATCHES "School")
    message(FATAL_ERROR "A stored world went to school:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" ${world} --seconds 30 --save-world "${TEST_DIR}/whole.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The whole run failed:\n${output}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/second.world" "${TEST_DIR}/whole.world"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world that went on from its file is not the world that ran the whole time")
endif()
# A file that is no world, and options that are the stored world's own.
file(WRITE "${TEST_DIR}/broken.world" "evo-world 1\nsenses 1 2 3\n")
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/broken.world" --seconds 5
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^Invalid world: its brains have another layout")
    message(FATAL_ERROR "A broken world was not refused:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/first.world" --seed 9 --seconds 5
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^--load-world and --open-world go on with a stored world")
    message(FATAL_ERROR "A seed for a stored world was not refused:\n${output}")
endif()
