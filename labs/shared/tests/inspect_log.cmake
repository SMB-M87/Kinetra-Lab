# An `--inspect` run with `--log DIR` writes one file of JSON lines (SMB-M87/Kinetra#402):
# `<LAB>.run` `started` with the seed first, its configuration with the ticks, the inspected one's
# state as `<LAB>.inspect` records, and `ended` at the last tick. EXPECTED lists the records'
# messages and ticks in order, `<message>@<tick>`, so a state is logged once and again only when it
# changes, never every tick.
# Arguments: PROGRAM, LAB, SEED, TICKS, ARGS (the rest of the command line, a list), EXPECTED (a
# list), TEST_DIR.
file(REMOVE_RECURSE "${TEST_DIR}")
execute_process(COMMAND "${PROGRAM}" --seed ${SEED} --ticks ${TICKS} ${ARGS} --log "${TEST_DIR}" --log-level trace
    RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${PROGRAM} failed (${result}): ${error}")
endif()
file(GLOB files "${TEST_DIR}/*")
list(LENGTH files count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "Expected one log file in ${TEST_DIR}, found: ${files}")
endif()
get_filename_component(name "${files}" NAME)
if(NOT name MATCHES "^${LAB}-${SEED}-[0-9]+-[0-9]+[.]jsonl$")
    message(FATAL_ERROR "Unexpected log file name: ${name}")
endif()
file(STRINGS "${files}" lines)

list(GET lines 0 first)
if(NOT first MATCHES "^\\{\"tick\":0,\"frame\":0,\"level\":\"info\",\"category\":\"${LAB}.run\",\"message\":\"started\",\"fields\":\\{\"seed\":${SEED},")
    message(FATAL_ERROR "The first line is not ${LAB}.run started with the seed: ${first}")
endif()
list(GET lines 1 second)
if(NOT second MATCHES "\"category\":\"${LAB}.run\",\"message\":\"configuration\".*\"mode\":\"inspect\".*\"ticks\":${TICKS}")
    message(FATAL_ERROR "The second line is not the configuration with the ticks: ${second}")
endif()
list(GET lines -1 last)
if(NOT last MATCHES "^\\{\"tick\":${TICKS},\"frame\":0,\"level\":\"info\",\"category\":\"${LAB}.run\",\"message\":\"ended\"")
    message(FATAL_ERROR "The last line is not ${LAB}.run ended at the last tick: ${last}")
endif()

set(found "")
foreach(line IN LISTS lines)
    if(line MATCHES "^\\{\"tick\":([0-9]+),\"frame\":0,\"level\":\"info\",\"category\":\"${LAB}[.]inspect\",\"message\":\"([^\"]+)\"")
        list(APPEND found "${CMAKE_MATCH_2}@${CMAKE_MATCH_1}")
    endif()
endforeach()
if(NOT found STREQUAL EXPECTED)
    message(FATAL_ERROR "Expected the records ${EXPECTED}, found ${found}")
endif()
