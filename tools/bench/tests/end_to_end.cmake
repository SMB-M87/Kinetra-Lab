# Runs a small experiment with event logs, runs it again on one thread and compares the two, by
# their output and by the first one's recording, then repeats one of its runs alone against the
# first, and checks that a changed recording, an unknown variant and a bad command are reported.
file(REMOVE_RECURSE "${TEST_DIR}")

function(bench expected_code)
    execute_process(COMMAND "${BENCH}" run "${EXPERIMENT}" ${ARGN}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL expected_code)
        message(FATAL_ERROR "kinetra_bench run ${ARGN} exited with ${code}, not ${expected_code}:\n${output}${error}")
    endif()
    set(output "${output}" PARENT_SCOPE)
    set(error "${error}" PARENT_SCOPE)
endfunction()

bench(0 --jobs 2 --output "${TEST_DIR}/first" --events)
foreach(file runs.csv summary.csv floors.csv recording.csv events/improved/test-environment-1.csv events/reciprocal/test-environment-2.csv)
    if(NOT EXISTS "${TEST_DIR}/first/${file}")
        message(FATAL_ERROR "The experiment wrote no ${file}")
    endif()
endforeach()

bench(0 --jobs 1 --output "${TEST_DIR}/second" --events --compare "${TEST_DIR}/first")
if(NOT output MATCHES "Every run equals the earlier output's")
    message(FATAL_ERROR "The second run did not equal the first:\n${output}")
endif()

# The recording alone, without the first run's output: equal, and for one run too.
file(COPY "${TEST_DIR}/first/recording.csv" DESTINATION "${TEST_DIR}/recorded")
bench(0 --output "${TEST_DIR}/third" --events --recorded "${TEST_DIR}/recorded/recording.csv")
if(NOT output MATCHES "Every run equals the recording")
    message(FATAL_ERROR "The third run did not equal the first one's recording:\n${output}")
endif()
bench(0 --variant improved --seed 1 --output "${TEST_DIR}/one" --events
    --recorded "${TEST_DIR}/recorded/recording.csv")
# A recording whose last value differs in one run is a difference, and one without events an error.
file(READ "${TEST_DIR}/recorded/recording.csv" recording)
string(REGEX REPLACE "[0-9a-f]\n$" "x\n" changed "${recording}")
file(WRITE "${TEST_DIR}/recorded/changed.csv" "${changed}")
bench(1 --output "${TEST_DIR}/third" --events --recorded "${TEST_DIR}/recorded/changed.csv")
if(NOT output MATCHES "reciprocal/test-environment/2: event_log" OR NOT output MATCHES "1 differences from the recording")
    message(FATAL_ERROR "The changed recording was not reported:\n${output}")
endif()
bench(2 --output "${TEST_DIR}/third" --recorded "${TEST_DIR}/recorded/recording.csv")
bench(2 --output "${TEST_DIR}/third" --events --recorded "${TEST_DIR}/recorded/none.csv")

# The replay command of one run, as runs.csv writes it, compared with the whole first run.
file(STRINGS "${TEST_DIR}/first/runs.csv" replay REGEX "^reciprocal,test-environment,2,")
if(NOT replay MATCHES "kinetra_bench run .*smoke\\.json --variant reciprocal --scenario test-environment --seed 2$")
    message(FATAL_ERROR "runs.csv holds no replay command for the run:\n${replay}")
endif()
bench(0 --variant reciprocal --scenario test-environment --seed 2 --compare "${TEST_DIR}/first")
if(NOT output MATCHES "1 runs of 10 s" OR NOT output MATCHES "Every run equals")
    message(FATAL_ERROR "The replay of one run did not equal its run in the experiment:\n${output}")
endif()

bench(2 --variant none)
if(NOT error MATCHES "The experiment has no variant none")
    message(FATAL_ERROR "An unknown variant was not named:\n${error}")
endif()
bench(2 --jobs 0)
# Comparing with the directory it writes would compare the run with itself.
bench(2 --output "${TEST_DIR}/first" --compare "${TEST_DIR}/first")
# A command other than run is refused with the usage.
execute_process(COMMAND "${BENCH}" sweep "${EXPERIMENT}" RESULT_VARIABLE code ERROR_VARIABLE error)
if(NOT code EQUAL 2 OR NOT error MATCHES "Usage: kinetra_bench run")
    message(FATAL_ERROR "kinetra_bench sweep was not refused with the usage:\n${error}")
endif()
