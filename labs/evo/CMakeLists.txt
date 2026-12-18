# Evo: the Evolution lab (#263). Creatures with a small neural network go to school with the
# other labs' AI and then evolve in a meadow of their own.
# The schools of the release, one per habitat (schools/<habitat>.school), are compiled in, so
# a program reads them without holding a school and without a file beside it.
set(EVO_STORED_SCHOOL_TEXTS "")
foreach(habitat meadow maze rift open)
    file(READ schools/${habitat}.school school_text)
    string(APPEND EVO_STORED_SCHOOL_TEXTS "    R\"school(${school_text})school\",\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS schools/${habitat}.school)
endforeach()
configure_file(src/stored_school_texts.cpp.in stored_school_texts.cpp @ONLY)
# So is the open world of the release (worlds/open.world), in pieces below the 65,536
# characters a string literal may hold in every C++ compiler.
file(READ worlds/open.world evo_open_world_text)
string(LENGTH "${evo_open_world_text}" evo_open_world_length)
set(EVO_STORED_OPEN_WORLD "")
set(evo_open_world_at 0)
while(evo_open_world_at LESS evo_open_world_length)
    string(SUBSTRING "${evo_open_world_text}" ${evo_open_world_at} 60000 evo_open_world_piece)
    string(APPEND EVO_STORED_OPEN_WORLD "            R\"world(${evo_open_world_piece})world\",\n")
    math(EXPR evo_open_world_at "${evo_open_world_at} + 60000")
endwhile()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS worlds/open.world)
# With it, the creature code of the hunter founder its hand releases copies of (#910).
file(READ worlds/open.hunter EVO_STORED_OPEN_HUNTER)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS worlds/open.hunter)
configure_file(src/stored_open_world_text.cpp.in stored_open_world_text.cpp @ONLY)
add_library(kinetra_evo_logic src/application.cpp src/archive.cpp src/clusters.cpp src/hand.cpp src/brain.cpp src/ladder.cpp src/code.cpp src/configuration.cpp src/crafting.cpp src/crowd.cpp src/ecology.cpp src/genes.cpp src/graduates.cpp src/lessons.cpp src/observatory.cpp src/open_terrain.cpp src/open_world.cpp src/overlays.cpp src/random_state.cpp src/school_summaries.cpp src/senses.cpp src/settling.cpp src/snapshot.cpp src/stored_schools.cpp src/trials.cpp src/world.cpp src/world_state.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/stored_open_world_text.cpp ${CMAKE_CURRENT_BINARY_DIR}/stored_school_texts.cpp)
# stored_school_texts.cpp is written into the build tree and includes its header from src.
target_include_directories(kinetra_evo_logic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(kinetra_evo_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_evo_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# kinetra_lab/debug.h is headless: the menu rows that every Lab application shares.
target_link_libraries(kinetra_evo_logic PUBLIC Kinetra::Simulation kinetra_lab)
# The school watches other labs through their headless logic libraries. It is the one place
# where this lab includes another application's headers, kept apart from kinetra_evo_logic
# and private to this target, so the creatures themselves depend on Kinetra only.
add_library(kinetra_evo_school src/school/curricula.cpp src/school/demo_teacher.cpp src/school/boids_teacher.cpp src/school/dotio_teacher.cpp src/school/encounter.cpp src/school/founders.cpp
    src/school/habitat_school.cpp src/school/i4sim_teacher.cpp src/school/school_run.cpp)
find_package(Threads REQUIRED)
target_link_libraries(kinetra_evo_school PUBLIC kinetra_evo_logic Threads::Threads
    PRIVATE kinetra_demo_logic kinetra_dotio_logic kinetra_i4sim_logic)
# Evo's saved generations and worlds in the run's store (evo/saves.h): presentation, not logic.
add_library(kinetra_evo_saves src/saves.cpp)
target_link_libraries(kinetra_evo_saves PUBLIC kinetra_evo_logic kinetra_lab_storage)
# The film: an animated GIF writer for recordings of a run. It needs nothing, not even Kinetra.
add_library(kinetra_evo_film src/film/gif.cpp)
target_compile_features(kinetra_evo_film PUBLIC cxx_std_20)
target_include_directories(kinetra_evo_film PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_evo_tests PREFIX kinetra_evo
        SOURCES tests/application_tests.cpp tests/archive_tests.cpp tests/body_tests.cpp tests/brain_tests.cpp tests/clusters_tests.cpp tests/code_tests.cpp tests/crowd_tests.cpp tests/film_tests.cpp tests/graduates_tests.cpp tests/ladder_tests.cpp tests/mind_tests.cpp tests/movement_tests.cpp tests/night_tests.cpp tests/observatory_tests.cpp tests/open_world_tests.cpp tests/overlays_tests.cpp tests/plants_tests.cpp tests/random_state_tests.cpp tests/saves_tests.cpp tests/school_run_tests.cpp tests/school_tests.cpp tests/settling_tests.cpp tests/trials_tests.cpp tests/world_state_tests.cpp tests/world_tests.cpp
        LIBRARIES kinetra_evo_school kinetra_evo_film kinetra_evo_saves kinetra_lab_testing Kinetra::TestArtifacts)
    kinetra_i4sim_bundle_blueprints(kinetra_evo_tests)
    # The cases of the random streams' text test a helper of the logic library's own.
    target_include_directories(kinetra_evo_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
endif()
# Schools the founders and shows their meadow in a window, or runs it without one
# (--seconds) and prints its census; without the runtime only the latter. kinetra_lab_storage:
# the command line and its paths in UTF-8 (#925).
add_executable(kinetra_evo src/main.cpp)
target_link_libraries(kinetra_evo PRIVATE kinetra_evo_school kinetra_evo_saves kinetra_lab kinetra_lab_storage)
kinetra_i4sim_bundle_blueprints(kinetra_evo)
# Holds the school of every habitat again and replaces the stored records, which the next
# build compiles in. No build runs it: it is for a change of the rules a school is held
# under, and takes about eight minutes in a Release build and far longer in a Debug build.
set(evo_hold_schools "")
foreach(habitat meadow maze rift open)
    list(APPEND evo_hold_schools COMMAND kinetra_evo --habitat ${habitat}
        --hold-school ${CMAKE_CURRENT_SOURCE_DIR}/schools/${habitat}.school)
endforeach()
add_custom_target(kinetra_evo_hold_schools ${evo_hold_schools} USES_TERMINAL VERBATIM)
# Stores the open world of the release again, which the next build compiles in. No build runs
# them: a release runs one of them once. `found` begins the world with the stored schools'
# graduates; `advance` lets the stored world live on under today's rules and tops up
# its depleted schools before storing. Both simulate ten minutes in a few Release build seconds.
set(evo_open_world ${CMAKE_CURRENT_SOURCE_DIR}/worlds/open.world)
add_custom_target(kinetra_evo_found_open_world
    COMMAND kinetra_evo --graduates --habitat open --settle --seed 4 --seconds 600 --save-world ${evo_open_world}
    USES_TERMINAL VERBATIM)
# Stores the hunter founder of the open world's hand again: the hunters' pupil of Demo for the
# world's seed, of a few Release build seconds. A release runs it when Demo's school changes.
add_custom_target(kinetra_evo_hold_open_hunter
    COMMAND kinetra_evo --seed 4 --hold-hunter ${CMAKE_CURRENT_SOURCE_DIR}/worlds/open.hunter
    USES_TERMINAL VERBATIM)
add_custom_target(kinetra_evo_advance_open_world
    COMMAND kinetra_evo --open-world --seconds 600 --admit-graduates --save-world ${evo_open_world}
    USES_TERMINAL VERBATIM)
kinetra_executable_icon(kinetra_evo)
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_evo_presentation src/presentation/map.cpp src/presentation/presentation.cpp src/presentation/recording.cpp
        src/presentation/session.cpp)
    # kinetra_lab_storage: the run's store in the guide's memory (kinetra_lab/guide.h).
    target_link_libraries(kinetra_evo_presentation
        PUBLIC kinetra_evo_logic kinetra_lab kinetra_lab_storage Kinetra::Runtime PRIVATE kinetra_evo_film)
    target_compile_definitions(kinetra_evo PRIVATE EVO_RUNTIME)
    target_link_libraries(kinetra_evo PRIVATE kinetra_evo_presentation)
    # Without a school, so the smoke run does not wait for Demo's showcases.
    kinetra_lab_add_smoke(evo kinetra_evo --unschooled)
    # A short film of a run, written next to the build's other test output.
    if(BUILD_TESTING AND KINETRA_TEST_GRAPHICS)
        kinetra_lab_smoke_log(evo-record record_log)
        kinetra_lab_smoke_log(evo-open-world-hunter hunter_log)
        kinetra_lab_smoke_log(evo-load-world-no-hunter no_hunter_log)
        add_test(NAME kinetra_smoke:evo-record COMMAND kinetra_evo --unschooled --seconds 6 --speed 4 --brain
            --record ${CMAKE_CURRENT_BINARY_DIR}/evo-smoke.gif ${record_log})
        set_tests_properties(kinetra_smoke:evo-record PROPERTIES LABELS "graphics;unit" TIMEOUT 120
            PASS_REGULAR_EXPRESSION "Filmed 31 frames")
        # The hand's hunter of a stored world in a window (#910): the release's world gets the
        # hunter stored with it; the same file loaded as any stored world has none to release.
        add_test(NAME kinetra_smoke:evo-open-world-hunter
            COMMAND kinetra_evo --open-world --data memory --frames 2 ${hunter_log})
        set_tests_properties(kinetra_smoke:evo-open-world-hunter PROPERTIES LABELS "graphics;unit" TIMEOUT 120
            PASS_REGULAR_EXPRESSION "Hand: HUNTERS releases the hunter stored with the release's world")
        add_test(NAME kinetra_smoke:evo-load-world-no-hunter
            COMMAND kinetra_evo --load-world ${CMAKE_CURRENT_SOURCE_DIR}/worlds/open.world --data memory --frames 2 ${no_hunter_log})
        set_tests_properties(kinetra_smoke:evo-load-world-no-hunter PROPERTIES LABELS "graphics;unit" TIMEOUT 120
            PASS_REGULAR_EXPRESSION "Hand: no HUNTERS, this world was stored without a hunter founder")
    endif()
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    # The explain cards (README, "On screen"): nothing on screen without a card in any world, the
    # first start without a tour or hints, and the debug menu's cards. Needs the presentation library,
    # not a window.
    kinetra_add_doctest(kinetra_evo_explain_tests PREFIX kinetra_evo_explain
        SOURCES tests/explain_tests.cpp LIBRARIES kinetra_evo_presentation)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    kinetra_add_doctest(kinetra_evo_presentation_tests PREFIX kinetra_evo_graphics
        SOURCES tests/presentation_tests.cpp LIBRARIES kinetra_evo_presentation kinetra_lab_testing
        LABELS graphics)
endif()
kinetra_lab_add_argument_check(kinetra_evo_arguments:seed-text kinetra_evo "^Invalid seed" --seed abc)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seconds-zero kinetra_evo "^Invalid seconds" --seconds 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:frames-zero kinetra_evo "^Invalid frame count" --frames 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:frames-and-seconds kinetra_evo
    "^--frames is for the window" --frames 5 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:speed-without-record kinetra_evo
    "^--speed and --brain are for --record" --speed 4)
kinetra_lab_add_argument_check(kinetra_evo_arguments:save-without-seconds kinetra_evo
    "^--save \\[DIR\\] is for a run without a window" --save generations)
# --save into a folder named outside ASCII stores the generation there, without a window (#925).
kinetra_lab_add_non_ascii_folder(kinetra_evo_arguments:save-non-ascii kinetra_evo --save evo-seed4-2s.evo OFF
    --unschooled --seed 4 --seconds 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:load-missing kinetra_evo
    "^Cannot read no-such-file.evo" --load no-such-file.evo --seconds 5)
if(BUILD_TESTING)
    # A run stores its generations, and a second run starts from the last one.
    add_test(NAME kinetra_evo_generations COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/generations"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/generations.cmake")
    set_tests_properties(kinetra_evo_generations PROPERTIES LABELS unit TIMEOUT 120)
    # A run prints a creature's code, and two copies of it duel, as text and from a file.
    add_test(NAME kinetra_evo_duel COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/duel"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/duel.cmake")
    set_tests_properties(kinetra_evo_duel PROPERTIES LABELS unit TIMEOUT 120)
    # A run stores its world, and a second run goes on from the file as the first would have.
    add_test(NAME kinetra_evo_arguments:world COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/world"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/world.cmake")
    set_tests_properties(kinetra_evo_arguments:world PROPERTIES LABELS unit TIMEOUT 120)
    add_test(NAME kinetra_evo_arguments:tournament COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/tournament"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/tournament.cmake")
    set_tests_properties(kinetra_evo_arguments:tournament PROPERTIES LABELS unit TIMEOUT 120)
    # A school of two short classes writes its record, and a graduate in it duels.
    add_test(NAME kinetra_evo_arguments:hold-school COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/hold-school"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/hold_school.cmake")
    set_tests_properties(kinetra_evo_arguments:hold-school PROPERTIES LABELS unit TIMEOUT 120)
    # The schools of the release: a row per habitat, each with eight graduates and 48 duels.
    add_test(NAME kinetra_evo_arguments:stored-schools COMMAND kinetra_evo --stored-schools)
    set_tests_properties(kinetra_evo_arguments:stored-schools PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION
        "\n +meadow +8 +900 +48 [^\n]+\n +maze +8 +900 +48 [^\n]+\n +rift +8 +900 +48 [^\n]+\n +open +8 +900 +48 ")
    # The speed table takes only a seed and a length; its rows run in a Release build, by hand.
    add_test(NAME kinetra_evo_arguments:speed-table COMMAND kinetra_evo --speed-table --settle)
    set_tests_properties(kinetra_evo_arguments:speed-table PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "^--speed-table takes only --seed, --seconds, --brain-kind, --reward, --movement and --ecology\n$")
    # A world of flow: a star and plants bear the food (#653).
    add_test(NAME kinetra_evo_arguments:ecology-flow COMMAND kinetra_evo --unschooled --ecology flow --seconds 2)
    set_tests_properties(kinetra_evo_arguments:ecology-flow PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "Ecology: flow, a star and plants that bear the food\n +seconds +creatures ")
    # --save and --save-world without a value in a store kept in memory say that it keeps nothing.
    add_test(NAME kinetra_evo_arguments:save-in-memory
        COMMAND kinetra_evo --unschooled --seconds 2 --save --save-world --data memory)
    set_tests_properties(kinetra_evo_arguments:save-in-memory PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION
        "\nStored 1 generations in memory, kept nothing past the run\nStored the world at tick [0-9]+ as evo/worlds/[0-9]+-[0-9]+-tick[0-9]+\\.world in memory, kept nothing past the run\n")
    # A founded world moves as bodies unless told otherwise (#713), and glides when told.
    add_test(NAME kinetra_evo_arguments:movement-default COMMAND kinetra_evo --unschooled --seconds 1)
    set_tests_properties(kinetra_evo_arguments:movement-default PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "(^|\n)Movement: bodies\n +seconds +creatures ")
    add_test(NAME kinetra_evo_arguments:movement-glide
        COMMAND kinetra_evo --unschooled --movement glide --seconds 1)
    set_tests_properties(kinetra_evo_arguments:movement-glide PROPERTIES LABELS unit TIMEOUT 30
        FAIL_REGULAR_EXPRESSION "Movement: bodies")
    # A world of graduates: no lab's school, and a census column per habitat's school.
    add_test(NAME kinetra_evo_arguments:graduates COMMAND kinetra_evo --graduates --seconds 1)
    set_tests_properties(kinetra_evo_arguments:graduates PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION
        "^Graduates: 32 of the schools of the meadow \\(tribe 0\\), the maze \\(tribe 1\\), the rift \\(tribe 2\\) and the open world \\(tribe 3\\)\nMovement: bodies\n +seconds +creatures +meadow +maze +rift +open +food [^\n]+\n +0 +48 +12 +12 +12 +12 +160 ")
    # The stored world of the release goes on, with a census column per habitat's school.
    add_test(NAME kinetra_evo_arguments:open-world COMMAND kinetra_evo --open-world --seconds 1)
    set_tests_properties(kinetra_evo_arguments:open-world PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION
        "^Loaded the open world of seed 4 at tick [0-9]+ with [0-9]+ creatures from this release\nMovement: bodies\n +seconds +creatures +meadow +maze +rift +open +food ")
    add_test(NAME kinetra_evo_arguments:school-i4sim COMMAND kinetra_evo --school i4sim --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-i4sim PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 +0 +0 +48 +160 ")
    # The matrix of variations, off by default: two cells a subject, each watched half as long.
    add_test(NAME kinetra_evo_arguments:school-cells COMMAND kinetra_evo --school i4sim --school-cells 2 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-cells PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "School: [0-9]+ lessons from i4sim, error")
    # Reynolds' flocks as a subject of Demo's school (#633), off by default: 80,696 lessons of
    # Demo's scenarios on seed 1, and 14,400 of three flocks of 16 for 30 s. About 80 s in the
    # coverage job and 105 s on a slow runner: the limit leaves a runner 2x slower room (#875).
    add_test(NAME kinetra_evo_arguments:school-boids COMMAND kinetra_evo --school demo --school-boids --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-boids PROPERTIES LABELS unit TIMEOUT 240
        PASS_REGULAR_EXPRESSION "School: 95096 lessons from Demo, error")
    # The labs' debug layers as a second target of a mind's attention (#633), off by default.
    add_test(NAME kinetra_evo_arguments:school-debug-layers
        COMMAND kinetra_evo --school i4sim --school-debug-layers --brain-kind mind --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-debug-layers PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "School: [0-9]+ lessons from i4sim, error")
    # A pupil's exam on unseen seeds (#644): Dotio's pupil of seed 1 on seed 101. About 95 s in the
    # coverage job, and over 120 s on a slow runner: the limit leaves a runner 2x slower room (#875).
    add_test(NAME kinetra_evo_arguments:school-exam COMMAND kinetra_evo --school-exam 1 --school dotio)
    set_tests_properties(kinetra_evo_arguments:school-exam PROPERTIES LABELS unit TIMEOUT 300
        PASS_REGULAR_EXPRESSION "\nExam: the Dotio pupil of seed 1 on seeds 101 to 101: 0\\.0268, mean 0\\.0268\n")
endif()
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-exam-unschooled kinetra_evo
    "^--school-exam only takes" --school-exam 2 --unschooled)
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-exam-zero kinetra_evo
    "^Invalid exam seed count" --school-exam 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:hold-school-debug-layers kinetra_evo
    "^--hold-school only takes" --hold-school school.txt --school-debug-layers)
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-cells-out-of-range kinetra_evo
    "^Invalid number of school cells" --school-cells 9)
kinetra_lab_add_argument_check(kinetra_evo_arguments:save-world-without-seconds kinetra_evo
    "^--save-world \\[FILE\\] is for a run without a window" --save-world open.world)
kinetra_lab_add_argument_check(kinetra_evo_arguments:save-world-of-a-duel kinetra_evo
    "^--save-world stores a world that lives by the lab's own rules" --duel a b --seconds 5 --save-world duel.world)
# A stored world would lose the food and the missing rescue of one line (#999).
kinetra_lab_add_argument_check(kinetra_evo_arguments:save-world-of-one-founder kinetra_evo
    "^--save-world stores a world that lives by the lab's own rules" --one-founder --seconds 5 --save-world one.world)
kinetra_lab_add_argument_check(kinetra_evo_arguments:load-world-missing kinetra_evo
    "^Cannot read no-such-file.world" --load-world no-such-file.world --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:open-world-and-seed kinetra_evo
    "^--load-world and --open-world go on with a stored world" --open-world --seed 7 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:open-world-and-load-world kinetra_evo
    "^--open-world is the stored world of the release" --open-world --load-world a.world --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-unknown kinetra_evo
    "^Unknown school unknown" --school unknown --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:observe-without-seconds kinetra_evo
    "^--observe DIR is for a run without a window" --observe observed)
kinetra_lab_add_argument_check(kinetra_evo_arguments:observe-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --observe observed)
kinetra_lab_add_argument_check(kinetra_evo_arguments:code-without-seconds kinetra_evo
    "^--code is for a run without a window" --code)
kinetra_lab_add_argument_check(kinetra_evo_arguments:duel-and-school kinetra_evo
    "^--duel founds a meadow of its two creatures" --duel a b --school demo --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:duel-missing-file kinetra_evo
    "^Cannot read no-such-file.evo" --duel no-such-file.evo EVO1-AAAA --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:stored-schools-and-seed kinetra_evo
    "^--stored-schools takes no other option" --stored-schools --seed 3)
kinetra_lab_add_argument_check(kinetra_evo_arguments:graduates-and-school kinetra_evo
    "^--graduates founds a world of the stored schools' graduates" --graduates --school demo --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:classes-alone kinetra_evo
    "^--classes and --exam-seconds are for --hold-school FILE" --classes 2 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:hold-school-and-hunters kinetra_evo
    "^--hold-school only takes --habitat, --seed, --classes, --seconds, --exam-seconds, --school-cells, --school-boids and --school or --unschooled"
    --hold-school maze.school --hunters random)
kinetra_lab_add_argument_check(kinetra_evo_arguments:hold-hunter-and-world kinetra_evo
    "^--hold-hunter only takes --seed" --hold-hunter open.hunter --open-world)
kinetra_lab_add_argument_check(kinetra_evo_arguments:classes-zero kinetra_evo
    "^Invalid number of classes" --hold-school maze.school --classes 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:hunters-unknown kinetra_evo
    "^Unknown hunter school wolves" --hunters wolves --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:hunter-count-alone kinetra_evo
    "^--hunter-count is for --hunters" --hunter-count 4 --seconds 5)
if(BUILD_TESTING)
    # Hunters without a school join a meadow without one: 48 grazers and 5 hunters, counted
    # in the census's last two columns.
    add_test(NAME kinetra_evo_arguments:hunters COMMAND kinetra_evo --unschooled --hunters random
        --hunter-count 5 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:hunters PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +53 +48 .* +5 +0 +[0-9]+ +1.00 +1.00\n")
endif()
kinetra_lab_add_argument_check(kinetra_evo_arguments:habitat-unknown kinetra_evo
    "^Unknown habitat desert" --habitat desert --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:tools-need-rift kinetra_evo
    "^--tools requires --habitat rift" --tools --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:speed-zero kinetra_evo
    "^Invalid speed" --record film.gif --speed 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:handicap-unknown kinetra_evo
    "^Unknown handicap blind" --handicap blind --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-stored kinetra_evo
    "^--one-founder founds a new world" --one-founder --open-world --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-load kinetra_evo
    "^--one-founder founds a new world" --one-founder --load x.code --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-duel kinetra_evo
    "^--one-founder founds a new world" --one-founder --duel a b --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-load-world kinetra_evo
    "^--one-founder founds a new world" --one-founder --load-world x.world --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-tournament kinetra_evo
    "^--one-founder founds a new world" --one-founder --tournament --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-hold-school kinetra_evo
    "^--one-founder founds a new world" --one-founder --hold-school x.school --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-hold-hunter kinetra_evo
    "^--one-founder founds a new world" --one-founder --hold-hunter x.school --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:one-founder-school-exam kinetra_evo
    "^--one-founder founds a new world" --one-founder --school-exam 3 --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:crafts-alone kinetra_evo
    "^--crafts, --diligence and --drift are for --settle" --unschooled --crafts 2 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:drift-alone kinetra_evo
    "^--crafts, --diligence and --drift are for --settle" --unschooled --drift 0 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:diligence-high kinetra_evo
    "^Invalid diligence" --unschooled --settle --diligence 1.5 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:drift-negative kinetra_evo
    "^Invalid drift" --unschooled --settle --drift -0.1 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:body-drift-high kinetra_evo
    "^Invalid body drift" --unschooled --body-drift 2 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:body-drift-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --body-drift 0.1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:temperament-drift-high kinetra_evo
    "^Invalid temperament drift" --unschooled --temperament-drift 2 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:temperament-drift-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --temperament-drift 0.1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:evolve-mutation-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --evolve-mutation)
kinetra_lab_add_argument_check(kinetra_evo_arguments:evolve-mutation-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --evolve-mutation)
kinetra_lab_add_argument_check(kinetra_evo_arguments:brain-kind-unknown kinetra_evo
    "^Invalid brain kind" --unschooled --brain-kind cortex --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:brain-kind-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --brain-kind mind)
kinetra_lab_add_argument_check(kinetra_evo_arguments:brain-kind-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --brain-kind mind)
kinetra_lab_add_argument_check(kinetra_evo_arguments:movement-unknown kinetra_evo
    "^Invalid movement" --unschooled --movement swim --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:movement-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --movement body)
kinetra_lab_add_argument_check(kinetra_evo_arguments:movement-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --movement body)
kinetra_lab_add_argument_check(kinetra_evo_arguments:ecology-unknown kinetra_evo
    "^Invalid ecology" --unschooled --ecology soup --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:ecology-patches kinetra_evo
    "\n--ecology flow grows its food on plants" --unschooled --ecology flow --patches --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:ecology-load-world kinetra_evo
    "^This world is of --ecology pieces, which it keeps" --open-world --ecology flow --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:ecology-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --ecology flow)
kinetra_lab_add_argument_check(kinetra_evo_arguments:ecology-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --ecology flow)
kinetra_lab_add_argument_check(kinetra_evo_arguments:reward-reflex kinetra_evo
    "^--reward needs --brain-kind mind" --unschooled --reward 0.05 --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:reward-invalid kinetra_evo
    "^Invalid reward rate" --unschooled --brain-kind mind --reward 2 --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:reward-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --reward 0.05)
kinetra_lab_add_argument_check(kinetra_evo_arguments:reward-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --reward 0.05)
kinetra_lab_add_argument_check(kinetra_evo_arguments:crafts-none kinetra_evo
    "^Invalid number of crafts" --unschooled --settle --crafts 0 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:settle-tools kinetra_evo
    "^--settle and --tools do not go together yet" --unschooled --habitat rift --tools --settle --seconds 5)
if(BUILD_TESTING)
    # Food in patches is named before the census, which starts with the usual 160 pieces.
    # Without bodies creatures pass through each other, as before v0.3.0; a school or a tournament
    # keeps the rules it was held under, so it refuses the option.
    add_test(NAME kinetra_evo_arguments:no-bodies COMMAND kinetra_evo --unschooled --no-bodies --seconds 1)
    set_tests_properties(kinetra_evo_arguments:no-bodies PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 ")
    # A child's hue and pattern drift, and the meadow is the same: the census of one second.
    add_test(NAME kinetra_evo_arguments:body-drift COMMAND kinetra_evo --unschooled --body-drift 0.1 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:body-drift PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 ")
    # A child's temperament drifts; in the first second no child is born yet.
    add_test(NAME kinetra_evo_arguments:temperament-drift
        COMMAND kinetra_evo --unschooled --temperament-drift 0.1 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:temperament-drift PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 ")
    # A line's mutation factors adapt at birth; in the first second no child is born yet.
    add_test(NAME kinetra_evo_arguments:evolve-mutation
        COMMAND kinetra_evo --unschooled --evolve-mutation --seconds 1)
    set_tests_properties(kinetra_evo_arguments:evolve-mutation PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "mut rate +mut step\n +0 +48 .* +1.00 +1.00\n")
    # A world of minds (#651), of converted reflex founders: it says so, and its census starts
    # with its 48 founders.
    add_test(NAME kinetra_evo_arguments:brain-kind COMMAND kinetra_evo --unschooled --brain-kind mind --seconds 1)
    set_tests_properties(kinetra_evo_arguments:brain-kind PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Brains: minds\n(.*\n)* +0 +48 ")
    # Reward learning in a world of minds (#651 step 3): it says its rate, and the census starts
    # as the world without it.
    add_test(NAME kinetra_evo_arguments:reward
        COMMAND kinetra_evo --unschooled --brain-kind mind --reward 0.05 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:reward PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Brains: minds\nReward: rate 0.05\n(.*\n)* +0 +48 ")
    add_test(NAME kinetra_evo_arguments:no-bodies-school COMMAND kinetra_evo --hold-school x.school --no-bodies)
    set_tests_properties(kinetra_evo_arguments:no-bodies-school PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "^--hold-school only takes")
    # A run observed writes its files and says how many observations it made: one a minute
    # and one at the end.
    add_test(NAME kinetra_evo_arguments:observe COMMAND kinetra_evo --unschooled --settle --seconds 65
        --observe ${CMAKE_CURRENT_BINARY_DIR}/observed)
    set_tests_properties(kinetra_evo_arguments:observe PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "\nObserved 2 times in [^\n]*observed\n")
    add_test(NAME kinetra_evo_arguments:patches COMMAND kinetra_evo --unschooled --patches --seconds 1)
    set_tests_properties(kinetra_evo_arguments:patches PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Food: in 3 patches\n[^\n]*\n +0 +48 +48 +0 +0 +160 ")
    # One line (#945): one grazer at the start, and none walks in when it is the only one. Its
    # meadow starts sparse (#999): 60 pieces of food, not 160.
    add_test(NAME kinetra_evo_arguments:one-founder COMMAND kinetra_evo --unschooled --one-founder --seconds 2)
    set_tests_properties(kinetra_evo_arguments:one-founder PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Founders: one grazer, no rescue\nFood: 60 pieces at the start, 2 a second, at most 160\n.*\n +0 +1 +1 +0 +0 +60 [^\n]*\n +2 +[0-9]+ [^\n]* +0 +0 +0 +[0-9]+ +1.00 +1.00\n")
    # Ada's line (#1032): a settling meadow of one graduate prints the ladder the window's chips
    # show, at the times tools/evo_observe/pace.py reads for seed 1 (findings.md, the sparse meadow).
    add_test(NAME kinetra_evo_arguments:one-line-ladder
        COMMAND kinetra_evo --seed 1 --graduates --settle --one-founder --seconds 30)
    set_tests_properties(kinetra_evo_arguments:one-line-ladder PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "\nLadder: CHILD 5 s \\(gen 1\\), CAMP 28 s \\(gen 2\\), FIRE -, HUT -, FIELD -\n")
    # The sparse meadow of one line (#999) grows 2 pieces a second: 60 + 2 * 2 = 64 after two
    # seconds in which the founder eats none.
    add_test(NAME kinetra_evo_arguments:one-founder-regrowth COMMAND kinetra_evo --unschooled --one-founder --seconds 2)
    set_tests_properties(kinetra_evo_arguments:one-founder-regrowth PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +2 +1 +1 +0 +0 +64 ")
    # ... and holds at most 160 pieces: the line of seed 1 dies out within a minute, and the
    # food stops at the limit, not at the default 260.
    add_test(NAME kinetra_evo_arguments:one-founder-food-limit COMMAND kinetra_evo --unschooled --one-founder
        --seed 1 --seconds 120 --report 60)
    set_tests_properties(kinetra_evo_arguments:one-founder-food-limit PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +60 +[0-9]+ +[0-9]+ +0 +0 +160 [^\n]*\n +120 +0 +0 +0 +0 +160 ")
    # Under flow the plants bear the food (#999): the line names only the food at the start.
    add_test(NAME kinetra_evo_arguments:one-founder-flow COMMAND kinetra_evo --unschooled --one-founder
        --ecology flow --seconds 1)
    set_tests_properties(kinetra_evo_arguments:one-founder-flow PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Founders: one grazer, no rescue\nFood: 60 pieces at the start\n")
    # The issue's promise on seeds 1 to 10 (#999): a family at minute four, with FIRE and HUT on time.
    add_test(NAME kinetra_evo_arguments:one-founder-pace COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/one_founder_pace.cmake")
    set_tests_properties(kinetra_evo_arguments:one-founder-pace PROPERTIES LABELS slow TIMEOUT 600)
    # One line beside hunters (#945): the grazers get no rescue, but hunters that die out
    # still walk in, so the rescued column counts them.
    add_test(NAME kinetra_evo_arguments:one-founder-hunters COMMAND kinetra_evo --unschooled --one-founder
        --hunters random --hunter-count 3 --seed 1 --seconds 120 --report 120)
    set_tests_properties(kinetra_evo_arguments:one-founder-hunters PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "Founders: one grazer, no rescue\n.*\n +120 [^\n]* +[1-9][0-9]* +[0-9]+ +[0-9]+ +[0-9]+ +[0-9.]+ +[0-9.]+\n")
    # A meadow of the mute: after two seconds, the last column counts nobody calling.
    add_test(NAME kinetra_evo_arguments:handicap COMMAND kinetra_evo --unschooled --handicap mute --seconds 2)
    set_tests_properties(kinetra_evo_arguments:handicap PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Handicap: every creature is mute\n.*\n +2 +[0-9]+ [^\n]* +0 +1.00 +1.00\n$")
    # A settling meadow says so before the census and sums up its camps and its work after it.
    add_test(NAME kinetra_evo_arguments:settle COMMAND kinetra_evo --unschooled --settle --seconds 5)
    set_tests_properties(kinetra_evo_arguments:settle PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Settling: wood and stone appear.*\nSettling: [0-9]+ camps, [0-9]+ fires burning, [0-9]+ huts, [0-9]+ fields, [0-9]+ carts out, [0-9]+ kilns, [0-9]+ engines, [0-9]+ pieces of metal\nKnow-how: of [0-9]+ grazers [0-9]+ know fire, [0-9]+ building, [0-9]+ farming, [0-9]+ the wheel, [0-9]+ smelting, [0-9]+ the engine, [0-9]+ mining\nWork: [0-9]+ pieces gathered, [0-9]+ delivered, [^\n]*\nIndustry: [0-9]+ kilns built, [0-9]+ pieces of metal smelted, [0-9]+ engines made, [0-9]+ sowings by engines, [0-9]+ pieces of food lost to smoke\nDiligence: [^\n]*\nMining: [0-9]+ mines standing, [0-9]+ opened, [0-9]+ pieces of stone extracted\n")
    # With one craft the ladder ends at fire, and the summary names no other.
    add_test(NAME kinetra_evo_arguments:crafts COMMAND kinetra_evo --unschooled --settle --crafts 1 --seconds 5)
    set_tests_properties(kinetra_evo_arguments:crafts PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Know-how: of [0-9]+ grazers [0-9]+ know fire\nWork: ")
    # A run with fixed diligence says so: every grazer has the founders' value.
    add_test(NAME kinetra_evo_arguments:diligence
        COMMAND kinetra_evo --unschooled --settle --diligence 0.4 --drift 0 --seconds 5)
    set_tests_properties(kinetra_evo_arguments:diligence PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Diligence: 0.40 on average, from 0.40 to 0.40; founders have 0.40, and a child's differs by a step of 0.00")
endif()
