# Runs kinetra_evo with --graduates --settle --one-founder on seeds 1 to 10 for ten minutes
# (#999, direction D of #945). Checks the issue's promise: at minute four the line is a family
# of 8 to 20 on most seeds (6 or more of 10: the tester's reading of "most"), FIRE within 240 s
# and a HUT within 600 s on at least 8 of 10, and no line dies out before the first night. With
# the nights of #1048 the pace held on 9 of 10 (findings.md); a pack of three cost seed 5 its
# hut, so 8 leaves room for a rule of the night that the user tunes.
set(in_range 0)
set(on_pace 0)
set(table "")
foreach(seed RANGE 1 10)
    execute_process(COMMAND "${PROGRAM}" --graduates --settle --one-founder --seed ${seed} --seconds 600
            --report 240
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0 OR NOT output MATCHES "\n +240 +([0-9]+) ")
        message(FATAL_ERROR "Seed ${seed} did not run:\n${output}")
    endif()
    set(living ${CMAKE_MATCH_1})
    if(living EQUAL 0)
        message(FATAL_ERROR "The line of seed ${seed} died out before the first night")
    endif()
    if(living GREATER_EQUAL 8 AND living LESS_EQUAL 20)
        math(EXPR in_range "${in_range} + 1")
    endif()
    set(fire 9999)
    set(hut 9999)
    if(output MATCHES "lit its first fire at ([0-9]+)")
        set(fire ${CMAKE_MATCH_1})
    endif()
    if(output MATCHES "raised its first hut at ([0-9]+)")
        set(hut ${CMAKE_MATCH_1})
    endif()
    if(fire LESS 240 AND hut LESS 600)
        math(EXPR on_pace "${on_pace} + 1")
    endif()
    string(APPEND table "seed ${seed}: ${living} at 240 s, fire ${fire} s, hut ${hut} s\n")
endforeach()
if(in_range LESS 6 OR on_pace LESS 8)
    message(FATAL_ERROR "${in_range} of 10 seeds have a family of 8 to 20 (want 6 or more), "
        "${on_pace} of 10 keep the pace (want 8 or more):\n${table}")
endif()
message(STATUS "${in_range} of 10 in range, ${on_pace} of 10 on pace:\n${table}")
