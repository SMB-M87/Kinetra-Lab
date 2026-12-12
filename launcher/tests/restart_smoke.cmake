# Runs the launcher twice over one data folder (`--data DIR`), as a person who closes it and
# opens it again: the first run starts Dotio at HARD, the second without `--difficulty`. Fails
# unless both draw their frames, the first leaves Dotio's last difficulty in the folder, and the
# second reads it back without setting it aside (SMB-M87/Kinetra-Lab#475, step 4). That CALM MODE
# and SOUND survive a restart is checked through the same files by kinetra_menu's restart case.
file(REMOVE_RECURSE "${DATA_DIR}")
foreach(run "--difficulty;hard" "")
    execute_process(COMMAND "${LAUNCHER}" --variant dotio ${run} --seed 42 --data "${DATA_DIR}" --frames 60
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT code EQUAL 0 OR NOT output MATCHES "60 frames")
        message(FATAL_ERROR "kinetra --data ${DATA_DIR} ${run} exited with ${code}:\n${output}${error}")
    endif()
    if(NOT EXISTS "${DATA_DIR}/dotio/settings.json")
        message(FATAL_ERROR "kinetra --data ${DATA_DIR} ${run} kept no dotio/settings.json")
    endif()
    file(READ "${DATA_DIR}/dotio/settings.json" kept)
    if(NOT kept MATCHES "\"difficulty\": *\"hard\"")
        message(FATAL_ERROR "Dotio's last difficulty is not HARD after kinetra ${run}:\n${kept}")
    endif()
endforeach()
file(GLOB set_aside "${DATA_DIR}/*.unreadable" "${DATA_DIR}/dotio/*.unreadable")
if(set_aside)
    message(FATAL_ERROR "The second run set aside ${set_aside}")
endif()
file(REMOVE_RECURSE "${DATA_DIR}")
