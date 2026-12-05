# The smoke of `kinetra_bench tune` (#248, step 7): TUNING, one of Dotio's forces over two
# generations of the smoke experiment, run twice, on two threads and on one, gives the same
# tuning.csv, tuned variant, validation file and report; a candidate that fails the constraint
# ranks after every one that passes; the report holds the validation on held-out seeds. Then a
# tuning file with a metric the lab lacks is refused. CI runs only this smoke, never a full
# tuning.
cmake_minimum_required(VERSION 3.16)
file(REMOVE_RECURSE "${TEST_DIR}")

# Runs `kinetra_bench tune` with ARGN; requires an exit code in `allowed` and keeps the output.
function(tune allowed)
    execute_process(COMMAND "${BENCH}" tune ${ARGN}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code IN_LIST allowed)
        message(FATAL_ERROR "kinetra_bench tune ${ARGN} exited with ${code}, not one of ${allowed}:\n${output}${error}")
    endif()
    set(output "${output}" PARENT_SCOPE)
    set(error "${error}" PARENT_SCOPE)
endfunction()

# 0: the tuned variant passes; 1: it does not, as two training seeds may well give; never 2.
tune("0;1;3" "${TUNING}" --output "${TEST_DIR}/first" --jobs 2)
tune("0;1;3" "${TUNING}" --output "${TEST_DIR}/second" --jobs 1)
foreach(name tuning.csv tuned.json validation.json report.md)
    file(READ "${TEST_DIR}/first/${name}" first)
    file(READ "${TEST_DIR}/second/${name}" second)
    if(NOT first STREQUAL second)
        message(FATAL_ERROR "Two tunings with the same seed wrote different ${name}:\n${first}\n---\n${second}")
    endif()
endforeach()
if(NOT EXISTS "${TEST_DIR}/first/validation/runs.csv")
    message(FATAL_ERROR "The validation wrote no runs.csv")
endif()

file(STRINGS "${TEST_DIR}/first/tuning.csv" lines)
list(LENGTH lines count)
# The header, the baseline, and two generations of four candidates.
if(NOT count EQUAL 10)
    message(FATAL_ERROR "tuning.csv has ${count} lines, not 10:\n${lines}")
endif()
# Every candidate that fails the constraint ranks after every one that passes (1e7 per failure);
# the smoke's constraint bites, so both kinds are there, and the best passes.
set(failing 0)
set(passing 0)
foreach(line IN LISTS lines)
    if(line MATCHES "^[12],")
        if(line MATCHES ",routeless_ticks,")
            if(NOT line MATCHES ",routeless_ticks,1[0-9][0-9][0-9][0-9][0-9][0-9][0-9]\\.")
                message(FATAL_ERROR "A candidate that fails the constraint ranks too high: ${line}")
            endif()
            math(EXPR failing "${failing} + 1")
        elseif(line MATCHES ",,[0-9.e+-]+$")
            math(EXPR passing "${passing} + 1")
        else()
            message(FATAL_ERROR "A candidate's line is not as expected: ${line}")
        endif()
    endif()
endforeach()
if(failing EQUAL 0 OR passing EQUAL 0)
    message(FATAL_ERROR "The smoke needs candidates that fail and pass the constraint: ${failing} fail, ${passing} pass")
endif()
file(READ "${TEST_DIR}/first/report.md" report)
foreach(part "## Training" "and passes every constraint" "## Validation on held-out seeds" "Seeds 101, 102 (2)"
        "**Conclusion:**" "\"pursue\":")
    string(FIND "${report}" "${part}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "The report lacks ${part}:\n${report}")
    endif()
endforeach()

# A tuned metric the lab lacks is refused before any run.
file(READ "${TUNING}" text)
string(REPLACE "\"pursuit_s\"" "\"pursuit_seconds\"" text "${text}")
get_filename_component(tuning_dir "${TUNING}" DIRECTORY)
string(REPLACE "\"../../../labs/" "\"${tuning_dir}/../../../labs/" text "${text}")
file(WRITE "${TEST_DIR}/unknown-metric.json" "${text}")
tune("2" "${TEST_DIR}/unknown-metric.json" --output "${TEST_DIR}/unknown")
if(NOT error MATCHES "The lab has no metric pursuit_seconds; it has overlap_ticks")
    message(FATAL_ERROR "An unknown metric was not named:\n${error}")
endif()
