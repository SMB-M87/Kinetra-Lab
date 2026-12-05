# Runs a small experiment with event logs, runs it again on one thread and compares the two, by
# their output and by the first one's recording, then repeats one of its runs alone against the
# first, and checks that a changed recording, an unknown variant and a bad command are reported.
# Then the paired comparison: the two outputs against each other with `compare` (equivalent), and
# COMPARISON, an experiment with a baseline, whose copy of the baseline is equivalent and whose
# variant at half the speed is worse on throughput, and CONVERGENCE, an A/A under the convergence
# gates with an empty `numerics` object on one side, which passes every gate. Last VIOLATION, an
# experiment whose movers start touching, which violates the overlap invariant: the run fails
# with what it violated and its replay command, which repeats the violation.
file(REMOVE_RECURSE "${TEST_DIR}")

# Runs kinetra_bench with ARGN and requires `expected_code`; keeps its output and error.
function(bench_command expected_code)
    execute_process(COMMAND "${BENCH}" ${ARGN}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL expected_code)
        message(FATAL_ERROR "kinetra_bench ${ARGN} exited with ${code}, not ${expected_code}:\n${output}${error}")
    endif()
    set(output "${output}" PARENT_SCOPE)
    set(error "${error}" PARENT_SCOPE)
endfunction()

function(bench expected_code)
    bench_command(${expected_code} run "${EXPERIMENT}" ${ARGN})
    set(output "${output}" PARENT_SCOPE)
    set(error "${error}" PARENT_SCOPE)
endfunction()

bench(0 --jobs 2 --output "${TEST_DIR}/first" --events)
foreach(file runs.csv run.json summary.csv floors.csv recording.csv events/improved/test-environment-1.csv events/reciprocal/test-environment-2.csv)
    if(NOT EXISTS "${TEST_DIR}/first/${file}")
        message(FATAL_ERROR "The experiment wrote no ${file}")
    endif()
endforeach()

bench(0 --jobs 1 --output "${TEST_DIR}/second" --events --compare "${TEST_DIR}/first")
if(NOT output MATCHES "Every run equals the earlier output's")
    message(FATAL_ERROR "The second run did not equal the first:\n${output}")
endif()
# Without a baseline in the experiment, `run` compares nothing.
if(EXISTS "${TEST_DIR}/first/report.md" OR output MATCHES "Comparison")
    message(FATAL_ERROR "An experiment without a baseline was compared:\n${output}")
endif()
# Two outputs of one build: each variant equivalent to itself. Two seeds are too few for an
# interval, so the verdict is inconclusive (3), but every difference is zero.
bench_command(3 compare "${TEST_DIR}/first" "${TEST_DIR}/second" --output "${TEST_DIR}/compared")
if(NOT output MATCHES "improved against improved in the baseline output: inconclusive")
    message(FATAL_ERROR "compare did not pair the two outputs:\n${output}")
endif()
file(STRINGS "${TEST_DIR}/compared/comparison.csv" pooled REGEX "^improved,improved in the baseline output,products_per_hour,\\*,")
if(NOT pooled MATCHES ",difference,0,,,")
    message(FATAL_ERROR "The products of two equal outputs differ, or got an interval from two seeds:\n${pooled}")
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
# compare refuses an output without run.json, and two outputs of different experiments.
bench_command(2 compare "${TEST_DIR}/first" "${TEST_DIR}/recorded")
if(NOT error MATCHES "run.json")
    message(FATAL_ERROR "An output without run.json was not refused:\n${error}")
endif()
bench_command(1 run "${COMPARISON}" --output "${TEST_DIR}/comparison")
foreach(file comparison.csv report.md)
    if(NOT EXISTS "${TEST_DIR}/comparison/${file}")
        message(FATAL_ERROR "The comparison wrote no ${file}")
    endif()
endforeach()
file(READ "${TEST_DIR}/comparison/report.md" report)
if(NOT report MATCHES "\\| original-again \\| original \\| \\*\\*equivalent\\*\\* \\| every tier equivalent \\|"
   OR NOT report MATCHES "\\| original-half-speed \\| original \\| \\*\\*worse\\*\\* \\| tier 2, products per simulated hour \\|")
    message(FATAL_ERROR "The comparison did not find the copy equivalent and half the speed worse on throughput:\n${report}")
endif()
# Under the convergence gates, tier 1 in mover-seconds one-sided among them, an A/A passes every
# gate.
bench_command(0 run "${CONVERGENCE}" --output "${TEST_DIR}/convergence")
file(READ "${TEST_DIR}/convergence/report.md" report)
if(NOT report MATCHES "\\| step-200-again \\| step-200 \\| \\*\\*equivalent\\*\\* \\| every gate passes \\|"
   OR NOT report MATCHES "\\| 1 \\| SAFETY STOP cuts that are not negligible, and contacts, in mover- and pair-seconds \\(`steering_contact_s`\\) \\| lower \\| not worse: below max\\(0\\.05 per run, 10 % of the baseline\\) [^\n]*\\| not worse, a gate \\|"
   OR NOT output MATCHES "step-200-again against step-200: equivalent\n")
    message(FATAL_ERROR "The A/A under the convergence gates did not pass every gate:\n${report}${output}")
endif()
bench_command(2 compare "${TEST_DIR}/first" "${TEST_DIR}/comparison")
if(NOT error MATCHES "ran different experiments")
    message(FATAL_ERROR "Outputs of different experiments were compared:\n${error}")
endif()
# Comparing with the directory it writes would compare the run with itself.
bench(2 --output "${TEST_DIR}/first" --compare "${TEST_DIR}/first")
# A run that violates an invariant fails, after writing its tables, and names the violation and
# the command that repeats it; the replay fails alike.
bench_command(2 run "${VIOLATION}" --output "${TEST_DIR}/violation")
if(NOT output MATCHES "Invariant violated: improved/[^\n]*touching-start\\.json/1: overlap [0-9]+, first overlap at tick 1: 1 pair touching with SAFETY STOP on"
   OR NOT output MATCHES "replay: kinetra_bench run [^\n]*violation\\.json --variant improved --scenario [^\n]*touching-start\\.json --seed 1"
   OR NOT output MATCHES "1 runs violated an invariant")
    message(FATAL_ERROR "The seeded violation was not reported with its replay command:\n${output}")
endif()
file(STRINGS "${TEST_DIR}/violation/runs.csv" violated REGEX "^improved,")
# The violations and the first one's tick, then #245's causes and unguarded solves, none under
# Improved here.
if(NOT violated MATCHES ",[1-9][0-9]*,0,0,1,0,0,0,0,0,[0-9]+,[0-9]+,kinetra_bench run ")
    message(FATAL_ERROR "runs.csv holds no overlap count and first tick for the violation:\n${violated}")
endif()
string(REGEX MATCH "replay: ([^\n]*)" replay_line "${output}")
separate_arguments(replay_command UNIX_COMMAND "${CMAKE_MATCH_1}")
list(POP_FRONT replay_command)
bench_command(2 ${replay_command})
if(NOT output MATCHES "first overlap at tick 1:")
    message(FATAL_ERROR "The replay command did not repeat the violation:\n${output}")
endif()

# A command other than run is refused with the usage.
execute_process(COMMAND "${BENCH}" sweep "${EXPERIMENT}" RESULT_VARIABLE code ERROR_VARIABLE error)
if(NOT code EQUAL 2 OR NOT error MATCHES "Usage: kinetra_bench run" OR NOT error MATCHES "kinetra_bench compare")
    message(FATAL_ERROR "kinetra_bench sweep was not refused with the usage:\n${error}")
endif()
