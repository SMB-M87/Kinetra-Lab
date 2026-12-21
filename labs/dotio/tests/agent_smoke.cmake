file(REMOVE_RECURSE "${TEST_DIR}")

execute_process(COMMAND "${AGENT}" --policy rules --weights "${WEIGHTS}" --difficulty legendary
        --seeds 1001-1002 --cap-seconds 20 --jobs 2 --out "${TEST_DIR}"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "kinetra_dotio_agent exited with ${code}:\n${output}${error}")
endif()
set(weighted "${output}")
string(REGEX MATCHALL "\"seed\":100[12]," seeds "${output}")
list(LENGTH seeds count)
if(NOT count EQUAL 2 OR NOT output MATCHES "\"median\":" OR NOT output MATCHES "\"p10\":" OR NOT output MATCHES "\"best_seed\":")
    message(FATAL_ERROR "The agent printed no line per seed and no summary:\n${output}")
endif()
foreach(file rules-legendary-episodes.jsonl rules-legendary-summary.json records/rules-legendary-1001.run
        records/rules-legendary-1002.run)
    if(NOT EXISTS "${TEST_DIR}/${file}")
        message(FATAL_ERROR "The agent wrote no ${file}")
    endif()
endforeach()
file(GLOB replays "${TEST_DIR}/rules-legendary-best-*.txt")
if(NOT replays)
    message(FATAL_ERROR "The agent wrote no replay of its best seed")
endif()

execute_process(COMMAND "${AGENT}" --seeds 1001-1002 --cap-seconds 20
    RESULT_VARIABLE code OUTPUT_VARIABLE defaulted ERROR_VARIABLE error)
if(NOT code EQUAL 0 OR NOT defaulted STREQUAL weighted)
    message(FATAL_ERROR "Without --policy, --weights and --difficulty the agent did not play rules on legendary "
        "with the committed weights (${code}):\n${defaulted}${error}")
endif()

execute_process(COMMAND "${AGENT}" --cap-seconds 1
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
string(REGEX MATCHALL "\"policy\":\"rules\",\"difficulty\":\"legendary\",\"seed\":10[0-3][0-9]," lines "${output}")
list(LENGTH lines count)
if(NOT code EQUAL 0 OR NOT count EQUAL 32 OR NOT output MATCHES "\"episodes\":32,")
    message(FATAL_ERROR "kinetra_dotio_agent with only --cap-seconds 1 did not run the 32 seeds of its usage (${code}):\n${output}${error}")
endif()

execute_process(COMMAND "${DOTIO}" --replay "${TEST_DIR}/records/rules-legendary-1002.run"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0 OR NOT output MATCHES "\"passed\"")
    message(FATAL_ERROR "kinetra_dotio --replay did not play the agent's record (${code}):\n${output}${error}")
endif()

execute_process(COMMAND "${AGENT}" --policy flee --weights "${WEIGHTS}"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 2 OR NOT error MATCHES "--weights FILE goes only with --policy rules")
    message(FATAL_ERROR "kinetra_dotio_agent took weights for flee (${code}):\n${output}${error}")
endif()

execute_process(COMMAND "${TRAIN}" --difficulty legendary --seeds 1-2 --cap-seconds 5 --generations 1
        --population 4 --jobs 2 --out "${TEST_DIR}/trained"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0 OR NOT output MATCHES "\"generation\":1," OR NOT output MATCHES "\"stop\":\"generations\"")
    message(FATAL_ERROR "kinetra_dotio_agent_train did not train one generation (${code}):\n${output}${error}")
endif()
foreach(file weights-legendary.json training-legendary.jsonl)
    if(NOT EXISTS "${TEST_DIR}/trained/${file}")
        message(FATAL_ERROR "The trainer wrote no ${file}")
    endif()
endforeach()
execute_process(COMMAND "${AGENT}" --weights "${TEST_DIR}/trained/weights-legendary.json" --seeds 1-2
        --cap-seconds 5
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0 OR NOT output MATCHES "\"episodes\":2,")
    message(FATAL_ERROR "kinetra_dotio_agent did not play the trained weights (${code}):\n${output}${error}")
endif()

execute_process(COMMAND "${TRAIN}" --difficulty legendary --seeds 1-2 --cap-seconds 5 --generations 1
        --population 4 --jobs 2 --start "${TEST_DIR}/trained/weights-legendary.json"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0 OR NOT output MATCHES "\"start\":\"[^\"]*weights-legendary.json\"")
    message(FATAL_ERROR "kinetra_dotio_agent_train did not start from a weights file (${code}):\n${output}${error}")
endif()
foreach(start hand-set committed)
    execute_process(COMMAND "${TRAIN}" --difficulty legendary --seeds 1-1 --cap-seconds 2 --generations 1
            --population 2 --start ${start}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL 0 OR NOT output MATCHES "\"start\":\"${start}\"")
        message(FATAL_ERROR "kinetra_dotio_agent_train did not start from ${start} (${code}):\n${output}${error}")
    endif()
endforeach()
execute_process(COMMAND "${TRAIN}" --start "${TEST_DIR}/no-such-weights.json"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 2 OR NOT error MATCHES "Cannot read")
    message(FATAL_ERROR "kinetra_dotio_agent_train started from a missing file (${code}):\n${output}${error}")
endif()

execute_process(COMMAND "${TRAIN}" --generations 0
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 2 OR NOT error MATCHES "Invalid generations: 0")
    message(FATAL_ERROR "kinetra_dotio_agent_train took zero generations (${code}):\n${output}${error}")
endif()

file(STRINGS "${TEST_DIR}/trained/training-legendary.jsonl" logged)
list(LENGTH logged count)
list(GET logged -1 summary)
if(NOT count EQUAL 2 OR NOT summary MATCHES "\"stop\":\"generations\"")
    message(FATAL_ERROR "The training log of one generation holds no line for it and then the summary:\n${logged}")
endif()

foreach(seeds 5-4 1-100001 x-2 18446744073709551610-18446744073709551615)
    execute_process(COMMAND "${TRAIN}" --seeds ${seeds}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL 2 OR NOT error MATCHES "Invalid seeds: ${seeds}")
        message(FATAL_ERROR "kinetra_dotio_agent_train took the seeds ${seeds} (${code}):\n${output}${error}")
    endif()
endforeach()
