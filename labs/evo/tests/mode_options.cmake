cmake_minimum_required(VERSION 3.16)
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")

set(options
    --seed --school --unschooled --graduates --school-cells --school-debug-layers --school-boids --hunters
    --hunter-count --duel --imitation --experience --habitat --start --no-across --tools --patches --no-bodies
    --body-drift --temperament-drift --evolve-mutation --brain-kind --reward --movement --ecology --ground --seasons --carcasses --growth --roads --stores --bonds --asexual --acts
    --one-founder --night --night-pack --settle --crafts --diligence --drift --handicap --frames --seconds --report --record --scenes --scene
    --speed --brain --load --save --save-every --observe --code --data --log --log-level --tournament
    --hold-school --classes --exam-seconds --hold-hunter --school-exam --stored-schools --speed-table
    --load-world --open-world --save-world --admit-graduates --control-port --replay --to --send)
set(value--seed 3)
set(value--school dotio)
set(value--school-cells 2)
set(value--hunters random)
set(value--hunter-count 4)
set(value--duel a b)
set(value--habitat maze)
set(value--start river)
set(value--body-drift 0.1)
set(value--temperament-drift 0.1)
set(value--brain-kind reflex)
set(value--reward 0.05)
set(value--movement body)
set(value--ecology pieces)
set(value--ground watch)
set(value--seasons on)
set(value--carcasses on)
set(value--acts all)
set(value--growth on)
set(value--roads watch)
set(value--stores on)
set(value--night on)
set(value--night-pack 3)
set(value--crafts 2)
set(value--diligence 0.5)
set(value--drift 0.1)
set(value--handicap deaf)
set(value--frames 5)
set(value--seconds 1)
set(value--report 1)
set(value--record absent/film.gif)
set(value--scene 1)
set(value--speed 4)
set(value--load absent.evo)
set(value--save-every 1)
set(value--observe absent)
set(value--data memory)
set(value--log data)
set(value--log-level info)
set(value--tournament a b c)
set(value--hold-school absent/a.school)
set(value--classes 1)
set(value--exam-seconds 1)
set(value--hold-hunter absent/a.hunter)
set(value--school-exam 1)
set(value--load-world absent.world)
set(value--control-port 0)
set(value--replay absent.run)
set(value--to 5)
set(value--send absent.evo)

set(failures "")

function(run_evo limit)
    execute_process(COMMAND "${PROGRAM}" ${ARGN} WORKING_DIRECTORY "${TEST_DIR}" TIMEOUT ${limit}
        RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
    set(result "${result}" PARENT_SCOPE)
    set(stdout "${stdout}" PARENT_SCOPE)
    set(stderr "${stderr}" PARENT_SCOPE)
endfunction()

function(note_failure reason)
    string(SUBSTRING "${stdout}${stderr}" 0 200 said)
    string(REPLACE ";" " " line "${ARGN}")
    set(failures "${failures}\n${line}: ${reason}, exit ${result}, said: ${said}" PARENT_SCOPE)
endfunction()

function(refuses_the_rest)
    cmake_parse_arguments(MODE "" "" "COMMAND;TAKES" ${ARGN})
    foreach(option IN LISTS options)
        if(option IN_LIST MODE_TAKES OR option IN_LIST MODE_COMMAND)
            continue()
        endif()
        set(line ${MODE_COMMAND} ${option} ${value${option}})
        run_evo(5 ${line})
        if(NOT result STREQUAL "1" OR NOT stdout STREQUAL "" OR NOT stderr MATCHES "^--")
            note_failure("not refused" ${line})
        endif()
    endforeach()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

function(takes_up_to reason)
    run_evo(60 ${ARGN})
    if(NOT result STREQUAL "1" OR NOT stderr MATCHES "^${reason}")
        note_failure("expected '${reason}'" ${ARGN})
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

run_evo(5 --no-such-option)
string(REGEX MATCHALL "--[a-z]+(-[a-z]+)*" named "${stderr}")
list(REMOVE_DUPLICATES named)
foreach(option IN LISTS named)
    if(NOT option IN_LIST options)
        string(APPEND failures "\n${option} is in the usage text and not in this test: add it to the modes that take it")
    endif()
endforeach()
foreach(option IN LISTS options)
    if(NOT option IN_LIST named)
        string(APPEND failures "\n${option} is in this test and not in the usage text")
    endif()
endforeach()

set(stored_world_takes --seconds --report --save --save-every --save-world --admit-graduates --observe --code
    --frames --record --scenes --scene --speed --brain --imitation --experience --no-bodies --body-drift
    --temperament-drift --evolve-mutation --brain-kind --reward --movement --ecology --ground --seasons --carcasses --growth --roads --stores --bonds --asexual --acts --data --log --log-level --control-port --send)
refuses_the_rest(COMMAND --open-world --seconds 1 TAKES ${stored_world_takes})
refuses_the_rest(COMMAND --load-world absent.world --seconds 1 TAKES ${stored_world_takes})
refuses_the_rest(COMMAND --tournament a b c --seconds 1
    TAKES --seed --habitat --imitation --experience --tools --patches)
refuses_the_rest(COMMAND --hold-school absent/a.school
    TAKES --habitat --seed --classes --seconds --exam-seconds --school --unschooled --school-cells --school-boids)
refuses_the_rest(COMMAND --hold-hunter absent/a.hunter TAKES --seed)
refuses_the_rest(COMMAND --school-exam 1
    TAKES --seed --school --school-cells --school-boids --school-debug-layers --brain-kind)
refuses_the_rest(COMMAND --stored-schools)
refuses_the_rest(COMMAND --speed-table --seconds 1
    TAKES --seed --brain-kind --reward --movement --ecology)
refuses_the_rest(COMMAND --control-port 0
    TAKES --record --observe --log --log-level --seed --school --unschooled --graduates --school-cells
    --school-debug-layers --school-boids --hunters --hunter-count --duel --imitation --experience --habitat
    --start --no-across --tools --patches --no-bodies --body-drift --temperament-drift --evolve-mutation
    --brain-kind --reward --movement --ecology --ground --seasons --carcasses --growth --roads --stores --bonds --asexual --acts --one-founder --night --night-pack --settle --crafts
    --diligence --drift --handicap --load --load-world --open-world)

set(rules --imitation --experience --no-bodies --body-drift 0.1 --temperament-drift 0.1 --evolve-mutation
    --brain-kind mind --reward 0.05 --movement body --ecology pieces --ground watch --seasons on --carcasses on --growth on --roads watch --stores on --bonds --asexual --acts all)
takes_up_to("Cannot read absent.evo" --control-port 0 --load absent.evo ${rules} --seed 3 --habitat regions
    --start river --no-across --patches --settle --crafts 2 --diligence 0.5 --drift 0.1 --handicap deaf --night on
    --night-pack 3 --school-cells 2 --school-boids --school-debug-layers --record a.run --observe absent
    --log data --log-level info)
takes_up_to("Cannot read absent.evo" --control-port 0 --duel absent.evo absent.evo --habitat rift --tools)
takes_up_to("--graduates founds a world of the stored schools' graduates" --control-port 0 --graduates --school demo
    --hunters random --hunter-count 4 --one-founder)
takes_up_to("--graduates founds a world of the stored schools' graduates" --control-port 0 --graduates --unschooled)
takes_up_to("Cannot read absent.world" --control-port 0 --load-world absent.world ${rules} --record a.run
    --observe absent --log data --log-level info)
takes_up_to("Cannot read absent.world" --load-world absent.world ${rules} --seconds 1 --report 1 --save
    --save-every 1 --save-world --observe absent --code --data memory --log data --log-level info)
takes_up_to("(Cannot read absent.world|This build has no window)" --load-world absent.world --record film.gif
    --seconds 1 --speed 4 --brain)
takes_up_to("(Cannot read absent.world|This build has no window)" --load-world absent.world --frames 1)
takes_up_to("(Cannot read absent.world|This build has no window)" --load-world absent.world --record film.gif
    --scene 2 --seconds 1)
takes_up_to("Cannot read absent.world" --load-world absent.world --scenes --seconds 1 --log data --data memory)
takes_up_to("Cannot read absent.evo" --open-world --send absent.evo --seconds 1)
takes_up_to("--send FILE sends a creature into a stored world" --send absent.evo --seconds 1)
takes_up_to("--tournament needs at least three" --tournament a b --seconds 1 --seed 3 --habitat rift --imitation
    --experience --tools --patches)
takes_up_to("--reward needs --brain-kind mind" --speed-table --seed 3 --seconds 1 --brain-kind reflex --reward 0.05
    --movement glide --ecology flow)
takes_up_to("Cannot write " --hold-school absent/a.school --habitat maze --seed 3 --classes 1 --seconds 1
    --exam-seconds 1 --school i4sim --school-cells 2 --school-boids)

if(failures)
    message(FATAL_ERROR "A mode does not keep to the options it takes:${failures}")
endif()
