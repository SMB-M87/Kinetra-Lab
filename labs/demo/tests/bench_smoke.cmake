# Runs Demo's smoke experiment with event logs on two threads, then again on one thread against
# the first, and checks that the second equals the first, by its runs and its event logs. Then
# the comparison by Demo's objective: the comparison smoke experiment finds reciprocal avoidance's
# copy equivalent and legacy steering worse on contact, and `compare` finds two outputs of it
# equivalent, each variant against itself. Last, the convergence smoke experiment, an A/A at 240
# ticks per second under the convergence gates, passes every gate.
file(REMOVE_RECURSE "${TEST_DIR}")

# Runs kinetra_bench with ARGN and fails unless it exits with `expected`.
function(bench_command expected)
    execute_process(COMMAND "${BENCH}" ${ARGN}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL expected)
        message(FATAL_ERROR "kinetra_bench ${ARGN} exited with ${code}, not ${expected}:\n${output}${error}")
    endif()
    set(output "${output}" PARENT_SCOPE)
endfunction()

function(bench)
    bench_command(0 run "${EXPERIMENT}" ${ARGN})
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

# A candidate worse exits with 1; the copy is equivalent, legacy steering decided on tier 2.
bench_command(1 run "${COMPARISON}" --output "${TEST_DIR}/comparison")
file(READ "${TEST_DIR}/comparison/report.md" report)
if(NOT report MATCHES "\\| reciprocal-again \\| reciprocal \\| \\*\\*equivalent\\*\\* \\| every tier equivalent \\|"
   OR NOT report MATCHES "\\| legacy \\| reciprocal \\| \\*\\*worse\\*\\* \\| tier 2, pair-seconds in contact")
    message(FATAL_ERROR "The comparison did not find the copy equivalent and legacy steering worse on contact:\n${report}")
endif()
if(NOT EXISTS "${TEST_DIR}/comparison/comparison.csv")
    message(FATAL_ERROR "The comparison wrote no comparison.csv")
endif()
# Two outputs of one build: every variant equivalent to itself, exit 0.
bench_command(1 run "${COMPARISON}" --jobs 1 --output "${TEST_DIR}/comparison-again")
bench_command(0 compare "${TEST_DIR}/comparison" "${TEST_DIR}/comparison-again" --output "${TEST_DIR}/compared")
foreach(variant reciprocal reciprocal-again legacy)
    if(NOT output MATCHES "\n${variant} against ${variant} in the baseline output: equivalent")
        message(FATAL_ERROR "compare did not find ${variant} equivalent to itself:\n${output}")
    endif()
endforeach()

# Under the convergence gates, at another tick rate than Demo's, an A/A passes every gate.
bench_command(0 run "${CONVERGENCE}" --output "${TEST_DIR}/convergence")
file(READ "${TEST_DIR}/convergence/report.md" report)
if(NOT report MATCHES "\\| tick-240-again \\| tick-240 \\| \\*\\*equivalent\\*\\* \\| every gate equivalent \\|"
   OR NOT output MATCHES "tick-240-again against tick-240: equivalent\n")
    message(FATAL_ERROR "The A/A under the convergence gates did not pass every gate:\n${report}${output}")
endif()
