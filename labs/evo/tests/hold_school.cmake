# Runs kinetra_evo: a school of two short classes in the maze, from founders without school so
# the test does not wait for the labs. Checks what the program says and the record it writes,
# and that a graduate's code in the record duels.
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")
set(record "${TEST_DIR}/maze.school")
execute_process(COMMAND "${PROGRAM}" --unschooled --habitat maze --seed 6 --classes 2 --seconds 30
        --exam-seconds 20 --hold-school "${record}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "^School of the maze: 2 classes of 30 s from seed 6; each graduate takes 6 duels of 20 s")
    message(FATAL_ERROR "The school was not held:\n${output}")
endif()
# A row per class, with its seed and the line of founders without school.
if(NOT output MATCHES "\n +6 +none +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+\n +7 +none ")
    message(FATAL_ERROR "The classes were not reported:\n${output}")
endif()
if(NOT output MATCHES "\nExam: the graduates won [0-9]+ of 12 duels against the pupils they began as"
        OR NOT output MATCHES "\nWrote 2 graduates to ")
    message(FATAL_ERROR "The exam was not reported:\n${output}")
endif()
if(output MATCHES "School:")
    message(FATAL_ERROR "Founders without school went to a lab's school:\n${output}")
endif()
file(READ "${record}" text)
if(NOT text MATCHES "^evo-school 1\nhabitat maze\nclass-seconds 30\nduel-seconds 20\nforage-seconds 60\ngraduates 2\ng 6 0 [^\n]+ EVO1-[A-Za-z0-9_-]+\ng 7 0 [^\n]+ EVO1-[A-Za-z0-9_-]+\n$")
    message(FATAL_ERROR "The record is not a school of two graduates:\n${text}")
endif()
string(REGEX MATCH "EVO1-[A-Za-z0-9_-]+" code "${text}")
execute_process(COMMAND "${PROGRAM}" --habitat maze --seed 5 --seconds 5 --duel "${code}" "${code}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "Duel after 5 s: tribe 0 [0-9]+ of 24, tribe 1 [0-9]+ of 24: ")
    message(FATAL_ERROR "A graduate of the record did not duel:\n${output}")
endif()
# A record that cannot be written ends the run before any class is held.
execute_process(COMMAND "${PROGRAM}" --unschooled --classes 1 --seconds 30 --hold-school "${TEST_DIR}/no-such-directory/maze.school"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^Cannot write ")
    message(FATAL_ERROR "A record that cannot be written was not refused:\n${output}")
endif()
