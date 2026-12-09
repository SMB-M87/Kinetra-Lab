# Runs kinetra_evo: a run that prints the code of a creature, then a duel of that code, given
# as text, against the same code saved in a file, a duel that a broken code ends, and a duel
# against its deaf twin among patches. Checks what the program says.
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")
execute_process(COMMAND "${PROGRAM}" --unschooled --seed 4 --seconds 20 --code
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "Code of creature [0-9]+ \\(tribe 0, grazer, generation [0-9]+")
    message(FATAL_ERROR "The run did not print a code:\n${output}")
endif()
string(REGEX MATCH "EVO1-[A-Za-z0-9_-]+" code "${output}")
if(NOT code)
    message(FATAL_ERROR "No code in:\n${output}")
endif()
file(WRITE "${TEST_DIR}/creature.evo" "${code}\n")
execute_process(COMMAND "${PROGRAM}" --seed 5 --seconds 10 --duel "${code}" "${TEST_DIR}/creature.evo"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "Duel after 10 s: tribe 0 [0-9]+ of 24, tribe 1 [0-9]+ of 24: ")
    message(FATAL_ERROR "The duel failed:\n${output}")
endif()
if(output MATCHES "School")
    message(FATAL_ERROR "A duel went to school:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --seconds 10 --duel "${code}" "EVO1-AAAA"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^The second duelist: Invalid creature code")
    message(FATAL_ERROR "A broken code was not refused:\n${output}")
endif()
# The handicap is the second duelist's: tribe 1 is the creature's deaf twin.
execute_process(COMMAND "${PROGRAM}" --seed 5 --seconds 10 --patches --handicap deaf
        --duel "${code}" "${TEST_DIR}/creature.evo"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "Handicap: tribe 1 is deaf\nMovement: bodies\nFood: in 3 patches\n"
        OR NOT output MATCHES "Duel after 10 s: tribe 0 [0-9]+ of 24, tribe 1 [0-9]+ of 24: ")
    message(FATAL_ERROR "The duel against a deaf twin failed:\n${output}")
endif()
