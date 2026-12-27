file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")
set(world --unschooled --habitat open --settle --seed 3)
execute_process(COMMAND "${PROGRAM}" ${world} --seconds 20 --save-world "${TEST_DIR}/first.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nStored the world at tick 1200 in ")
    message(FATAL_ERROR "The world was not stored:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/first.world" --seconds 10 --report 10
        --save-world "${TEST_DIR}/second.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "^Loaded the open world of seed 3 at tick 1200 with [0-9]+ creatures from "
        OR NOT output MATCHES "\n +20 +[0-9]+ [^\n]+\n +30 +[0-9]+ "
        OR NOT output MATCHES "\nStored the world at tick 1800 in ")
    message(FATAL_ERROR "The stored world did not go on:\n${output}")
endif()
if(output MATCHES "School")
    message(FATAL_ERROR "A stored world went to school:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" ${world} --seconds 30 --save-world "${TEST_DIR}/whole.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The whole run failed:\n${output}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/second.world" "${TEST_DIR}/whole.world"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world that went on from its file is not the world that ran the whole time")
endif()
execute_process(COMMAND "${PROGRAM}" ${world} --seconds 30 --save --save-every 10 --save-world
        --data "${TEST_DIR}/data"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nStored 3 generations in [^\n]*data\n"
        OR NOT output MATCHES "\nStored the world at tick 1800 as evo/worlds/[0-9]+-[0-9]+-tick000000001800.world in ")
    message(FATAL_ERROR "The run's store did not keep the world:\n${output}")
endif()
file(GLOB stored_worlds "${TEST_DIR}/data/evo/worlds/*-tick000000001800.world")
file(GLOB stored_generations "${TEST_DIR}/data/evo/generations/*-seed3-*s.evo")
list(LENGTH stored_generations generations)
if(NOT generations EQUAL 3)
    message(FATAL_ERROR "The run's store holds ${generations} generations, not 3: ${stored_generations}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol ${stored_worlds} "${TEST_DIR}/whole.world"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world in the run's store is not the world of the file: ${stored_worlds}")
endif()
file(WRITE "${TEST_DIR}/broken.world" "evo-world 2\nsenses 1 2 3\n")
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/broken.world" --seconds 5
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^Invalid world: its brains have another layout")
    message(FATAL_ERROR "A broken world was not refused:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/first.world" --seed 9 --seconds 5
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^--load-world and --open-world go on with a stored world")
    message(FATAL_ERROR "A seed for a stored world was not refused:\n${output}")
endif()

execute_process(COMMAND "${PROGRAM}" --unschooled --seed 3 --movement body --seconds 5
        --save-world "${TEST_DIR}/bodies.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nMovement: bodies\n")
    message(FATAL_ERROR "A world of bodies was not stored:\n${output}")
endif()
file(STRINGS "${TEST_DIR}/bodies.world" version LIMIT_COUNT 1)
if(NOT version STREQUAL "evo-world 7")
    message(FATAL_ERROR "A world of bodies was stored as '${version}'")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/bodies.world" --seconds 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "^Loaded the meadow of seed 3 at tick 300 with [0-9]+ creatures from [^\n]+\nMovement: bodies\n")
    message(FATAL_ERROR "A world of bodies did not go on as bodies:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/bodies.world" --movement glide --seconds 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^This world is of bodies, which --movement glide would drop")
    message(FATAL_ERROR "--movement glide for a world of bodies was not refused:\n${output}")
endif()

execute_process(COMMAND "${PROGRAM}" --open-world --seconds 1 --admit-graduates
        --save-world "${TEST_DIR}/release.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nAdmitted [0-9]+ school graduates at tick ([0-9]+)\n")
    message(FATAL_ERROR "The release world was not advanced and saved with its graduates:\n${output}")
endif()
set(release_tick "${CMAKE_MATCH_1}")
if(NOT output MATCHES "\nStored the world at tick ${release_tick} in ")
    message(FATAL_ERROR "The release world was not saved at the admission tick:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/release.world" --seconds 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "^Loaded the open world of seed 4 at tick ${release_tick} with ")
    message(FATAL_ERROR "The release world could not continue from its saved tick:\n${output}")
endif()

execute_process(COMMAND "${PROGRAM}" --open-world --seconds 1 --admit-graduates
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^--admit-graduates requires --open-world and --save-world FILE")
    message(FATAL_ERROR "Admission outside release preparation was not refused:\n${output}")
endif()
set(flow --unschooled --ecology flow --seed 4)
execute_process(COMMAND "${PROGRAM}" ${flow} --seconds 20 --save-world "${TEST_DIR}/flow-first.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world of flow was not stored:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/flow-first.world" --seconds 10
        --save-world "${TEST_DIR}/flow-second.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nEcology: flow")
    message(FATAL_ERROR "The stored world of flow did not go on:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" ${flow} --seconds 30 --save-world "${TEST_DIR}/flow-whole.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The whole run of flow failed:\n${output}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/flow-second.world"
        "${TEST_DIR}/flow-whole.world" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world of flow that went on from its file is not the one that ran the whole time")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/flow-first.world" --ecology pieces --seconds 5
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "This world is of --ecology flow, which it keeps")
    message(FATAL_ERROR "A world of flow went on as pieces:\n${output}")
endif()

set(ground --unschooled --settle --ground on --seed 4)
execute_process(COMMAND "${PROGRAM}" ${ground} --seconds 20 --save-world "${TEST_DIR}/ground-first.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nGround: on, ")
    message(FATAL_ERROR "The world with a ground was not stored:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/ground-first.world" --seconds 10
        --save-world "${TEST_DIR}/ground-second.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nGround: on, ")
    message(FATAL_ERROR "The stored world with a ground did not go on:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" ${ground} --seconds 30 --save-world "${TEST_DIR}/ground-whole.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The whole run with a ground failed:\n${output}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/ground-second.world"
        "${TEST_DIR}/ground-whole.world" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world with a ground that went on is not the one that ran the whole time")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/ground-first.world" --ground watch --seconds 5
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^This world is of --ground on, which it keeps")
    message(FATAL_ERROR "A world with a ground changed its mode:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --open-world --ground watch --seconds 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nGround: watch, ")
    message(FATAL_ERROR "The release world did not take a ground:\n${output}")
endif()

set(seasons --unschooled --settle --seasons on --seed 4)
execute_process(COMMAND "${PROGRAM}" ${seasons} --seconds 20 --save-world "${TEST_DIR}/seasons-first.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nSeasons: on, a year of 1200 s" OR output MATCHES "\nGround: ")
    message(FATAL_ERROR "The world with seasons was not stored:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/seasons-first.world" --seconds 10
        --save-world "${TEST_DIR}/seasons-second.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nSeasons: on, ")
    message(FATAL_ERROR "The stored world with seasons did not go on:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" ${seasons} --seconds 30 --save-world "${TEST_DIR}/seasons-whole.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The whole run with seasons failed:\n${output}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/seasons-second.world"
        "${TEST_DIR}/seasons-whole.world" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world with seasons that went on is not the one that ran the whole time")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/seasons-first.world" --seasons off --seconds 5
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(result EQUAL 0 OR NOT output MATCHES "^This world has --seasons on, which it keeps")
    message(FATAL_ERROR "A world with seasons lost them:\n${output}")
endif()
set(bodies --unschooled --settle --carcasses on --growth on --seed 4)
execute_process(COMMAND "${PROGRAM}" ${bodies} --seconds 100 --save-world "${TEST_DIR}/bodies-first.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nCarcasses: on, " OR NOT output MATCHES "\nGrowth: on, ")
    message(FATAL_ERROR "The world with carcasses and growth was not stored:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/bodies-first.world" --seconds 10
        --save-world "${TEST_DIR}/bodies-second.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nCarcasses: on, ")
    message(FATAL_ERROR "The stored world with carcasses did not go on:\n${output}")
endif()
execute_process(COMMAND "${PROGRAM}" ${bodies} --seconds 110 --save-world "${TEST_DIR}/bodies-whole.world"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The whole run with carcasses failed:\n${output}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/bodies-second.world"
        "${TEST_DIR}/bodies-whole.world" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The world with carcasses that went on is not the one that ran the whole time")
endif()
foreach(option carcasses growth)
    execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/bodies-first.world" --${option} off --seconds 5
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(result EQUAL 0 OR NOT output MATCHES "^This world has --${option} on, which it keeps")
        message(FATAL_ERROR "A world lost its ${option}:\n${output}")
    endif()
endforeach()

foreach(name plain off)
    set(switched)
    if(name STREQUAL off)
        set(switched --carcasses off --growth off)
    endif()
    execute_process(COMMAND "${PROGRAM}" --unschooled --settle --seed 4 ${switched} --seconds 20
            --save-world "${TEST_DIR}/bodies-${name}.world"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0 OR output MATCHES "Carcasses: on|Growth: on")
        message(FATAL_ERROR "The world without carcasses and growth (${name}) failed:\n${output}")
    endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/bodies-plain.world"
        "${TEST_DIR}/bodies-off.world" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Carcasses and growth that are switched off changed the world")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/bodies-plain.world" --carcasses on --growth on
        --seconds 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nCarcasses: on, " OR NOT output MATCHES "\nGrowth: on, ")
    message(FATAL_ERROR "A stored world did not take carcasses and growth:\n${output}")
endif()

set(roads --graduates --settle --seed 4)
foreach(mode on watch)
    execute_process(COMMAND "${PROGRAM}" ${roads} --roads ${mode} --seconds 20
            --save-world "${TEST_DIR}/roads-first.world"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0 OR NOT output MATCHES "\nRoads: ${mode}, ")
        message(FATAL_ERROR "The world with --roads ${mode} was not stored:\n${output}")
    endif()
    file(STRINGS "${TEST_DIR}/roads-first.world" worn REGEX "^roads [1-9]")
    if(NOT worn)
        message(FATAL_ERROR "The world with --roads ${mode} stored no worn square")
    endif()
    execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/roads-first.world" --seconds 10
            --save-world "${TEST_DIR}/roads-second.world"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0 OR NOT output MATCHES "\nRoads: ${mode}, ")
        message(FATAL_ERROR "The stored world with --roads ${mode} did not go on:\n${output}")
    endif()
    execute_process(COMMAND "${PROGRAM}" ${roads} --roads ${mode} --seconds 30
            --save-world "${TEST_DIR}/roads-whole.world"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "The whole run with --roads ${mode} failed:\n${output}")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/roads-second.world"
            "${TEST_DIR}/roads-whole.world" RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "The world with --roads ${mode} that went on is not the one that ran the whole time")
    endif()
    foreach(other off on watch)
        execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/roads-first.world" --roads ${other}
                --seconds 1
            RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
        if(other STREQUAL mode)
            if(NOT result EQUAL 0)
                message(FATAL_ERROR "A world of --roads ${mode} refused its own mode:\n${output}")
            endif()
        elseif(result EQUAL 0 OR NOT output MATCHES "^This world is of --roads ${mode}, which it keeps")
            message(FATAL_ERROR "A world of --roads ${mode} became one of --roads ${other}:\n${output}")
        endif()
    endforeach()
endforeach()
foreach(name plain off)
    set(switched)
    if(name STREQUAL off)
        set(switched --roads off)
    endif()
    execute_process(COMMAND "${PROGRAM}" ${roads} ${switched} --seconds 20
            --save-world "${TEST_DIR}/roads-${name}.world"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0 OR output MATCHES "Roads: ")
        message(FATAL_ERROR "The world without roads (${name}) failed:\n${output}")
    endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${TEST_DIR}/roads-plain.world"
        "${TEST_DIR}/roads-off.world" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Roads that are switched off changed the world")
endif()
execute_process(COMMAND "${PROGRAM}" --load-world "${TEST_DIR}/roads-plain.world" --roads on --seconds 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nRoads: on, ")
    message(FATAL_ERROR "A stored world did not take roads:\n${output}")
endif()

execute_process(COMMAND "${PROGRAM}" --open-world --ground on --seasons on --seconds 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "\nGround: on, " OR NOT output MATCHES "\nSeasons: on, ")
    message(FATAL_ERROR "The release world did not take a ground and seasons:\n${output}")
endif()

foreach(start meadow river maze rift)
    foreach(switch default off)
        set(switched)
        if(switch STREQUAL off)
            set(switched --carcasses off)
        endif()
        execute_process(COMMAND "${PROGRAM}" --unschooled --one-founder --settle --habitat regions --start ${start}
                ${switched} --seed 4 --seconds 1
            RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
        if(NOT result EQUAL 0 OR output MATCHES "Growth: on")
            message(FATAL_ERROR "The launcher's world from ${start} (carcasses ${switch}) failed:\n${output}")
        endif()
        if(switch STREQUAL off AND output MATCHES "Carcasses: on")
            message(FATAL_ERROR "--carcasses off left carcasses in the launcher's world from ${start}:\n${output}")
        elseif(switch STREQUAL default AND NOT output MATCHES "\nCarcasses: on, ")
            message(FATAL_ERROR "The launcher's world from ${start} has no carcasses:\n${output}")
        endif()
    endforeach()
endforeach()
foreach(other "--habitat;regions" "--one-founder;--habitat;river" "--one-founder")
    execute_process(COMMAND "${PROGRAM}" --unschooled --settle ${other} --seed 4 --seconds 1
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0 OR output MATCHES "Carcasses: on|Growth: on")
        message(FATAL_ERROR "A world the launcher does not found has carcasses or growth (${other}):\n${output}")
    endif()
endforeach()
