cmake_minimum_required(VERSION 3.16)
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")

function(run_evo status reason)
    execute_process(COMMAND "${PROGRAM}" --open-world --data memory ${ARGN} ${LOG}
        WORKING_DIRECTORY "${TEST_DIR}" TIMEOUT 100
        RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
    if(NOT result STREQUAL "${status}" OR NOT "${stdout}${stderr}" MATCHES "${reason}")
        message(FATAL_ERROR "${ARGN}: expected exit ${status} and '${reason}', got ${result}: ${stdout}${stderr}")
    endif()
endfunction()

function(expect_only)
    file(GLOB found RELATIVE "${TEST_DIR}" "${TEST_DIR}/*")
    if(NOT "${found}" STREQUAL "${ARGN}")
        message(FATAL_ERROR "Expected the files '${ARGN}', found '${found}'")
    endif()
endfunction()

run_evo(1 "No scene 3 in the first 7 seconds of this world, 2 found" --record film.gif --scene 3 --seconds 7)
expect_only()
run_evo(1 "Cannot write absent/film.gif" --record absent/film.gif --scene 1 --seconds 2)
expect_only()

file(WRITE "${TEST_DIR}/film.gif" "an old film")
run_evo(1 "No scene 3" --record film.gif --scene 3 --seconds 7)
file(READ "${TEST_DIR}/film.gif" kept)
if(NOT kept STREQUAL "an old film")
    message(FATAL_ERROR "A scene that was not found changed the old film")
endif()
expect_only(film.gif)

run_evo(0 "Filmed 133 frames of scene 1 into film.gif" --record film.gif --scene 1 --seconds 2)
expect_only(film.gif)
file(READ "${TEST_DIR}/film.gif" start LIMIT 6 HEX)
if(NOT start STREQUAL "474946383961")
    message(FATAL_ERROR "The film of a scene is no GIF: ${start}")
endif()
