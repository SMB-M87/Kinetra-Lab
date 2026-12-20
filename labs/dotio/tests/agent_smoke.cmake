file(REMOVE_RECURSE "${TEST_DIR}")

execute_process(COMMAND "${AGENT}" --policy rules --weights "${WEIGHTS}" --difficulty legendary
        --seeds 1001-1002 --cap-seconds 20 --jobs 2 --out "${TEST_DIR}"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "kinetra_dotio_agent exited with ${code}:\n${output}${error}")
endif()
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

execute_process(COMMAND "${DOTIO}" --replay "${TEST_DIR}/records/rules-legendary-1002.run"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0 OR NOT output MATCHES "\"passed\"")
    message(FATAL_ERROR "kinetra_dotio --replay did not play the agent's record (${code}):\n${output}${error}")
endif()

execute_process(COMMAND "${AGENT}" --policy flee --weights "${WEIGHTS}"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 2 OR NOT error MATCHES "--weights FILE goes with --policy rules")
    message(FATAL_ERROR "kinetra_dotio_agent took weights for flee (${code}):\n${output}${error}")
endif()
