# Runs PROGRAM with a path outside ASCII on its command line, once in a folder named in the code
# page of Windows' CI runners (1252: Zoë) and once outside it (Zoë Ζωή 東京), where the narrow argv
# of Windows gives `?` (SMB-M87/Kinetra-Lab#925). Both folders lie in WORK, made afresh.
#
# With FILE: copies that file into the folder and runs `PROGRAM ARGS OPTION <copy>` (OPTION is
# --scene unless given); passes when each run exits with CODE and its output matches EXPECTED, so
# the program read the file.
# With KEPT: runs `PROGRAM ARGS OPTION <folder>/data` (OPTION is --data unless given); passes when
# each run exits with 0 and left KEPT in that folder, and nothing beside the two folders in WORK.
#
# Both names are spelled in UTF-8 here; CMake hands them to Windows as wide text.
set(names "Zoë" "Zoë Ζωή 東京")
file(REMOVE_RECURSE "${WORK}")
foreach(name IN LISTS names)
    set(folder "${WORK}/${name}")
    file(MAKE_DIRECTORY "${folder}")
    if(DEFINED FILE)
        if(NOT DEFINED OPTION)
            set(OPTION --scene)
        endif()
        get_filename_component(file_name "${FILE}" NAME)
        file(COPY "${FILE}" DESTINATION "${folder}")
        set(given ${OPTION} "${folder}/${file_name}")
    else()
        if(NOT DEFINED OPTION)
            set(OPTION --data)
        endif()
        set(given ${OPTION} "${folder}/data")
    endif()
    execute_process(COMMAND "${PROGRAM}" ${ARGS} ${given}
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
    string(REPLACE ";" " " run "${PROGRAM};${ARGS};${given}")
    if(DEFINED FILE)
        if(NOT code EQUAL CODE OR NOT "${output}${error}" MATCHES "${EXPECTED}")
            message(FATAL_ERROR "${run} exited with ${code}, not ${CODE} and output matching "
                "'${EXPECTED}':\n${output}${error}")
        endif()
    else()
        if(NOT code EQUAL 0)
            message(FATAL_ERROR "${run} exited with ${code}:\n${output}${error}")
        endif()
        if(NOT EXISTS "${folder}/data/${KEPT}")
            file(GLOB_RECURSE kept RELATIVE "${WORK}" "${WORK}/*")
            message(FATAL_ERROR "${run} left no ${KEPT} in ${folder}/data; ${WORK} holds: ${kept}")
        endif()
    endif()
endforeach()
# A path read as the code page lands beside the two folders, under a name of `?` or mojibake.
file(GLOB beside RELATIVE "${WORK}" "${WORK}/*")
list(REMOVE_ITEM beside ${names})
if(beside)
    message(FATAL_ERROR "Beside the two folders, ${WORK} holds: ${beside}")
endif()
file(REMOVE_RECURSE "${WORK}")
