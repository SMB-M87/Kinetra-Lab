# Runs Demo's smoke experiment with event logs on two threads, then again on one thread against
# the first, and checks that the second equals the first, by its runs and its event logs.
file(REMOVE_RECURSE "${TEST_DIR}")

function(bench)
    execute_process(COMMAND "${BENCH}" run "${EXPERIMENT}" ${ARGN}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "kinetra_bench run ${ARGN} exited with ${code}:\n${output}${error}")
    endif()
    set(output "${output}" PARENT_SCOPE)
endfunction()

bench(--jobs 2 --output "${TEST_DIR}/first" --events)
foreach(file runs.csv statistics.csv recording.csv events/reciprocal/corridor-1.csv events/legacy/terrain-24-2.csv)
    if(NOT EXISTS "${TEST_DIR}/first/${file}")
        message(FATAL_ERROR "The experiment wrote no ${file}")
    endif()
endforeach()
if(NOT output MATCHES "Variant legacy, 2 seeds per scenario")
    message(FATAL_ERROR "The experiment printed no statistics of the variant legacy:\n${output}")
endif()

bench(--jobs 1 --output "${TEST_DIR}/second" --events --compare "${TEST_DIR}/first")
if(NOT output MATCHES "Every run equals the earlier output's")
    message(FATAL_ERROR "The second run did not equal the first:\n${output}")
endif()
