# Runs kinetra_evo twice: a run that stores its generations, and a run that starts from the
# last of them. Checks the files and what the program says.
file(REMOVE_RECURSE "${TEST_DIR}")
execute_process(COMMAND "${PROGRAM}" --unschooled --seed 4 --seconds 20 --save "${TEST_DIR}" --save-every 8
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "Stored 3 generations")
    message(FATAL_ERROR "The storing run failed:\n${output}")
endif()
foreach(seconds 8 16 20)
    if(NOT EXISTS "${TEST_DIR}/evo-seed4-${seconds}s.evo")
        message(FATAL_ERROR "No generation was stored at ${seconds} seconds:\n${output}")
    endif()
endforeach()
execute_process(COMMAND "${PROGRAM}" --seed 5 --seconds 5 --habitat maze --load "${TEST_DIR}/evo-seed4-20s.evo"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "Loaded [0-9]+ creatures of seed 4 at tick 1200")
    message(FATAL_ERROR "The run from a stored generation failed:\n${output}")
endif()
if(output MATCHES "School")
    message(FATAL_ERROR "A run from a stored generation went to school:\n${output}")
endif()
if(NOT output MATCHES "Habitat: maze")
    message(FATAL_ERROR "A stored generation did not start in the maze:\n${output}")
endif()
