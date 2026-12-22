execute_process(
    COMMAND ${TEST_EXECUTOR} "${TEST_EXECUTABLE}" ${TEST_FILTER} --list-test-cases
    OUTPUT_VARIABLE output
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${TEST_EXECUTABLE} ${TEST_FILTER} --list-test-cases: ${result}\n${output}")
endif()
string(REPLACE "\n" ";" output "${output}")
set(script)
foreach(line ${output})
    if(line STREQUAL "===============================================================================" OR line MATCHES "^\\[doctest\\] ")
        continue()
    endif()
    string(APPEND script "set_tests_properties([==[${TEST_PREFIX}:${line}]==] PROPERTIES LABELS long)\n")
endforeach()
if(NOT script)
    message(FATAL_ERROR "${TEST_EXECUTABLE} ${TEST_FILTER} selects no test case to label long")
endif()
file(WRITE "${OUTPUT}" "${script}")
