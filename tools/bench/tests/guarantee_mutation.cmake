# The mutation check of a lab's guarantee gate (#245, step 9): runs EXPERIMENT, a smoke of the lab's
# guarantee-mutation.json, whose candidates are the guarantee (GUARANTEED) and deliberate faults in
# it (MUTATIONS, comma-separated bench variants of kinetra::GuaranteeMutation), against the baseline
# BASELINE, under the lab's contact gate METRIC (at most 0 in every run). The guarantee passes the
# gate and every mutation fails it on that gate, so the run exits with 1. A mutation that no longer
# touches in the smoke's runs fails this test: the smoke's floors or seeds then need new ones in
# which it does, found with guarantee-mutation.json.
file(REMOVE_RECURSE "${TEST_DIR}")
execute_process(COMMAND "${BENCH}" run "${EXPERIMENT}" --jobs 2 --output "${TEST_DIR}"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 1)
    message(FATAL_ERROR "The mutation check exited with ${code}, not 1 (a mutation that fails the gate):\n${output}${error}")
endif()
if(NOT output MATCHES "\n${GUARANTEED} against ${BASELINE}: equivalent\n")
    message(FATAL_ERROR "The guarantee did not pass the gate ${METRIC}:\n${output}")
endif()
string(REPLACE "," ";" mutations "${MUTATIONS}")
foreach(mutation IN LISTS mutations)
    if(NOT output MATCHES "\n${mutation} against ${BASELINE}: worse; gate ${METRIC}: worse")
        message(FATAL_ERROR "The mutation ${mutation} did not fail the gate ${METRIC}:\n${output}")
    endif()
endforeach()
message(STATUS "The guarantee passes ${METRIC}; every mutation fails it")
