# Renders the mockups of the launcher as cards (#937, scenes/launcher_cards.h) by name, twice, each
# time in a new process, and checks that every one is a 1920 x 1080 PNG at the root of the output
# (Gallery::style has no subdirectory) and that the two runs wrote the same bytes: every picture on
# a card is a frame a session drew at the capture seed, so a run that differs shows a seed or a
# timing that leaks into the record.
# Called by CTest as: cmake -DTOOL=<kinetra_capture> -DOUTPUT=<directory> -P launcher_cards.cmake
file(REMOVE_RECURSE "${OUTPUT}")
set(scenes launcher-cards-a-labs launcher-cards-a-demo launcher-cards-b-labs launcher-cards-b-demo
           launcher-cards-c-labs launcher-cards-c-demo)
foreach(run first second)
    execute_process(COMMAND "${TOOL}" "${OUTPUT}/${run}" ${scenes} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "kinetra_capture failed with ${result} on the ${run} run")
    endif()
endforeach()
file(GLOB_RECURSE written RELATIVE "${OUTPUT}/first" "${OUTPUT}/first/*")
list(SORT written)
set(expected ${scenes})
list(TRANSFORM expected APPEND ".png")
list(SORT expected)
if(NOT written STREQUAL expected)
    message(FATAL_ERROR "kinetra_capture wrote ${written}, not ${expected}")
endif()
foreach(scene ${scenes})
    set(file "${OUTPUT}/first/${scene}.png")
    # The signature, then the IHDR chunk: its length and type, then width and height big-endian.
    file(READ "${file}" header LIMIT 24 HEX)
    string(SUBSTRING "${header}" 0 16 signature)
    string(SUBSTRING "${header}" 32 16 size)
    if(NOT signature STREQUAL "89504e470d0a1a0a")
        message(FATAL_ERROR "${scene}.png is not a PNG file")
    endif()
    # 1920 = 0x780, 1080 = 0x438.
    if(NOT size STREQUAL "0000078000000438")
        message(FATAL_ERROR "${scene}.png is not 1920 x 1080: width and height ${size}")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${file}" "${OUTPUT}/second/${scene}.png"
                    RESULT_VARIABLE different)
    if(NOT different EQUAL 0)
        message(FATAL_ERROR "Two runs of ${scene} differ")
    endif()
endforeach()
