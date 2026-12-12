# Runs the launcher with `--data memory` under a fresh home folder, and fails unless it draws its
# frames and makes no data folder there: a run that keeps nothing writes nothing into a person's
# saved data (kinetra_lab::run_store). HOME, XDG_DATA_HOME and APPDATA all point into the folder,
# so the data folder of every platform (kinetra_lab::data_folder) would be inside it. Only the
# data folders are checked: a graphics driver may keep its own cache under HOME.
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
foreach(folder "${HOME_DIR}/data" "${HOME_DIR}/AppData" "${HOME_DIR}/.local/share/kinetra-lab")
    if(EXISTS "${folder}")
        message(FATAL_ERROR "kinetra --data memory made the data folder ${folder}")
    endif()
endforeach()
file(REMOVE_RECURSE "${HOME_DIR}")
