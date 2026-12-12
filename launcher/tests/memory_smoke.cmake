# Runs the launcher with `--data memory` under a fresh, empty home folder, and fails unless it
# draws its frames and leaves that folder empty: a run that keeps nothing writes nothing into a
# person's data folder (kinetra_lab::run_store). HOME, XDG_DATA_HOME and APPDATA all point into
# the folder, so the data folder of every platform is inside it.
file(REMOVE_RECURSE "${HOME_DIR}")
file(MAKE_DIRECTORY "${HOME_DIR}")
set(ENV{HOME} "${HOME_DIR}")
set(ENV{XDG_DATA_HOME} "${HOME_DIR}/data")
set(ENV{APPDATA} "${HOME_DIR}/AppData")
execute_process(COMMAND "${LAUNCHER}" --variant dotio --seed 42 --data memory --frames 120
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code EQUAL 0 OR NOT output MATCHES "120 frames")
    message(FATAL_ERROR "kinetra --data memory exited with ${code}:\n${output}${error}")
endif()
file(GLOB_RECURSE written LIST_DIRECTORIES true "${HOME_DIR}/*")
if(written)
    message(FATAL_ERROR "kinetra --data memory wrote into the home folder: ${written}")
endif()
file(REMOVE_RECURSE "${HOME_DIR}")
