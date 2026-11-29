# Runs a small sweep with event logs, runs it again on one thread and compares the two, then
# repeats one of its runs alone against the first, and checks that an unknown mode is an error.
file(REMOVE_RECURSE "${TEST_DIR}")

function(sweep expected_code)
    execute_process(COMMAND "${SWEEP}" "${SWEEP_FILE}" ${ARGN}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL expected_code)
        message(FATAL_ERROR "kinetra_i4sim_sweep ${ARGN} exited with ${code}, not ${expected_code}:\n${output}${error}")
    endif()
    set(output "${output}" PARENT_SCOPE)
endfunction()

sweep(0 --jobs 2 --output "${TEST_DIR}/first" --events)
foreach(file runs.csv summary.csv floors.csv events/improved/test-environment-1.csv events/reciprocal/test-environment-2.csv)
    if(NOT EXISTS "${TEST_DIR}/first/${file}")
        message(FATAL_ERROR "The sweep wrote no ${file}")
    endif()
endforeach()

sweep(0 --jobs 1 --output "${TEST_DIR}/second" --events --compare "${TEST_DIR}/first")
if(NOT output MATCHES "Every run equals the earlier sweep's")
    message(FATAL_ERROR "The second sweep did not equal the first:\n${output}")
endif()

# The replay command of one run, as runs.csv writes it, compared with the whole first sweep.
sweep(0 --mode reciprocal --floor test-environment --seed 2 --compare "${TEST_DIR}/first")
if(NOT output MATCHES "1 runs of 10 s" OR NOT output MATCHES "Every run equals")
    message(FATAL_ERROR "The replay of one run did not equal its run in the sweep:\n${output}")
endif()

sweep(2 --mode none)
# Comparing with the directory it writes would compare the sweep with itself.
sweep(2 --output "${TEST_DIR}/first" --compare "${TEST_DIR}/first")
