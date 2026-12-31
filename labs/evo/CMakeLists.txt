set(EVO_STORED_SCHOOL_TEXTS "")
foreach(habitat meadow maze rift open)
    file(READ schools/${habitat}.school school_text)
    string(APPEND EVO_STORED_SCHOOL_TEXTS "    R\"school(${school_text})school\",\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS schools/${habitat}.school)
endforeach()
configure_file(src/stored_school_texts.cpp.in stored_school_texts.cpp @ONLY)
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
file(READ worlds/open.hunter EVO_STORED_OPEN_HUNTER)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS worlds/open.hunter)
configure_file(src/stored_open_world_text.cpp.in stored_open_world_text.cpp @ONLY)
add_library(kinetra_evo_logic src/application.cpp src/archive.cpp src/births_deaths.cpp src/clusters.cpp src/hand.cpp src/hand_menu.cpp src/hand_move.cpp src/brain.cpp src/carcass.cpp src/climate.cpp src/ladder.cpp src/river.cpp src/rules.cpp src/run_end.cpp src/wayfaring.cpp src/code.cpp src/configuration.cpp src/crafting.cpp src/crowd.cpp src/ecology.cpp src/flood.cpp src/genes.cpp src/graduates.cpp src/ground.cpp src/inspection.cpp src/lessons.cpp src/lineage.cpp src/newcomer.cpp src/observatory.cpp src/open_terrain.cpp src/open_world.cpp src/overlays.cpp src/random_state.cpp src/regions.cpp src/senses.cpp src/settling.cpp src/snapshot.cpp src/stored_schools.cpp src/trials.cpp src/world.cpp src/world_state.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/stored_open_world_text.cpp ${CMAKE_CURRENT_BINARY_DIR}/stored_school_texts.cpp)
target_sources(kinetra_evo_logic PRIVATE src/picking.cpp)
target_sources(kinetra_evo_logic PRIVATE src/bonds.cpp src/roads.cpp src/stores.cpp)
target_sources(kinetra_evo_logic PRIVATE src/stories.cpp)
target_sources(kinetra_evo_logic PRIVATE src/migrations.cpp src/territories.cpp src/zoom_levels.cpp)
target_sources(kinetra_evo_logic PRIVATE src/director.cpp)
target_sources(kinetra_evo_logic PRIVATE src/captions.cpp)
target_sources(kinetra_evo_logic PRIVATE src/scene_run.cpp)
target_include_directories(kinetra_evo_logic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(kinetra_evo_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_evo_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_evo_logic PUBLIC Kinetra::Simulation kinetra_lab)
add_library(kinetra_evo_school src/school/curricula.cpp src/school/demo_teacher.cpp src/school/boids_teacher.cpp src/school/dotio_teacher.cpp src/school/encounter.cpp src/school/founders.cpp
    src/school/habitat_school.cpp src/school/i4sim_teacher.cpp)
target_link_libraries(kinetra_evo_school PUBLIC kinetra_evo_logic
    PRIVATE kinetra_demo_logic kinetra_dotio_logic kinetra_i4sim_logic)
add_library(kinetra_evo_saves src/destination.cpp src/saves.cpp)
target_link_libraries(kinetra_evo_saves PUBLIC kinetra_evo_logic kinetra_lab_storage)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_evo_tests PREFIX kinetra_evo
        SOURCES tests/application_tests.cpp tests/archive_tests.cpp tests/births_deaths_tests.cpp tests/body_tests.cpp tests/brain_tests.cpp tests/carcass_tests.cpp tests/climate_tests.cpp tests/clusters_tests.cpp tests/code_tests.cpp tests/crowd_tests.cpp tests/destination_tests.cpp tests/flood_tests.cpp tests/graduates_tests.cpp tests/ground_tests.cpp tests/hand_menu_tests.cpp tests/hand_move_tests.cpp tests/growth_tests.cpp tests/inspection_tests.cpp tests/ladder_tests.cpp tests/lives_shown_tests.cpp tests/run_end_tests.cpp tests/mind_tests.cpp tests/movement_tests.cpp tests/newcomer_tests.cpp tests/night_tests.cpp tests/observatory_tests.cpp tests/open_world_tests.cpp tests/overlays_tests.cpp tests/plants_tests.cpp tests/random_state_tests.cpp tests/regions_tests.cpp tests/river_tests.cpp tests/rules_tests.cpp tests/saves_tests.cpp tests/school_tests.cpp tests/systems_tests.cpp tests/settling_tests.cpp tests/trials_tests.cpp tests/world_state_tests.cpp tests/world_tests.cpp
        LIBRARIES kinetra_evo_school kinetra_demo_logic kinetra_i4sim_logic kinetra_evo_saves kinetra_lab_testing Kinetra::TestArtifacts)
    target_sources(kinetra_evo_tests PRIVATE tests/open_terrain_tests.cpp tests/picking_tests.cpp)
    target_sources(kinetra_evo_tests PRIVATE tests/stories_tests.cpp)
    target_sources(kinetra_evo_tests PRIVATE tests/migrations_tests.cpp tests/zoom_levels_tests.cpp)
    target_sources(kinetra_evo_tests PRIVATE tests/acts_tests.cpp tests/bonds_tests.cpp tests/two_parents_tests.cpp tests/road_tests.cpp tests/store_tests.cpp)
    target_sources(kinetra_evo_tests PRIVATE tests/director_tests.cpp)
    target_sources(kinetra_evo_tests PRIVATE tests/film_file_tests.cpp tests/scene_run_tests.cpp)
    kinetra_lab_label_long(kinetra_evo_tests kinetra_evo --source-file=*/application_tests.cpp,*/births_deaths_tests.cpp,*/carcass_tests.cpp,*/climate_tests.cpp,*/graduates_tests.cpp,*/ground_tests.cpp,*/night_tests.cpp,*/observatory_tests.cpp,*/overlays_tests.cpp,*/plants_tests.cpp,*/river_tests.cpp,*/road_tests.cpp,*/store_tests.cpp,*/school_tests.cpp,*/settling_tests.cpp,*/trials_tests.cpp,*/world_state_tests.cpp)
    kinetra_i4sim_bundle_blueprints(kinetra_evo_tests)
    kinetra_add_doctest(kinetra_evo_record_tests PREFIX kinetra_evo_record
        SOURCES tests/record_tests.cpp LIBRARIES kinetra_evo_logic Kinetra::Control LABELS long)
    kinetra_add_doctest(kinetra_evo_control_tests PREFIX kinetra_evo_control
        SOURCES tests/control_tests.cpp LIBRARIES kinetra_evo_saves kinetra_lab_testing Kinetra::Control LABELS long)
    target_include_directories(kinetra_evo_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    add_library(kinetra_evo_bench_adapter STATIC tests/bench_adapter.cpp)
    target_include_directories(kinetra_evo_bench_adapter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_evo_bench_adapter
        PUBLIC kinetra_evo_logic Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_evo_bench_adapter_tests PREFIX kinetra_evo_bench_adapter
        SOURCES tests/bench_adapter_tests.cpp LIBRARIES kinetra_evo_bench_adapter)
    add_test(NAME kinetra_evo_bench_smoke COMMAND ${CMAKE_COMMAND}
        "-DBENCH=$<TARGET_FILE:kinetra_bench>"
        "-DEXPERIMENT=${CMAKE_CURRENT_SOURCE_DIR}/experiments/smoke.json"
        "-DGATED=${CMAKE_CURRENT_SOURCE_DIR}/experiments/gated-smoke.json"
        "-DTUNING=${CMAKE_CURRENT_SOURCE_DIR}/experiments/tune-smoke.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/bench-smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bench_smoke.cmake")
    set_tests_properties(kinetra_evo_bench_smoke PROPERTIES LABELS "unit;long" TIMEOUT 300)
    add_test(NAME kinetra_evo_bench_standard
        COMMAND kinetra_bench run "${CMAKE_CURRENT_SOURCE_DIR}/experiments/standard.json"
            --output "${CMAKE_CURRENT_BINARY_DIR}/bench-standard" --events
            --recorded "${CMAKE_CURRENT_SOURCE_DIR}/experiments/standard.recording.csv")
    set_tests_properties(kinetra_evo_bench_standard PROPERTIES LABELS soak TIMEOUT 600
        PASS_REGULAR_EXPRESSION "Every run equals the recording")
endif()
add_executable(kinetra_evo_world_check tests/world_check.cpp)
target_include_directories(kinetra_evo_world_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(kinetra_evo_world_check PRIVATE kinetra_evo_logic)
if(EMSCRIPTEN)
    target_link_options(kinetra_evo_world_check PRIVATE "-sEXIT_RUNTIME=1")
endif()
if(BUILD_TESTING)
    add_test(NAME kinetra_evo_world_check COMMAND kinetra_evo_world_check)
    set_tests_properties(kinetra_evo_world_check PROPERTIES LABELS unit TIMEOUT 300)
    if(KINETRA_LAB_COVERAGE)
        set_target_properties(kinetra_evo_tests kinetra_evo_record_tests kinetra_evo_bench_adapter_tests
            kinetra_evo_world_check PROPERTIES EXCLUDE_FROM_ALL ON)
    endif()
endif()
add_executable(kinetra_evo src/main.cpp)
target_link_libraries(kinetra_evo PRIVATE kinetra_evo_school kinetra_evo_saves kinetra_lab kinetra_lab_storage
    Kinetra::Control)
kinetra_i4sim_bundle_blueprints(kinetra_evo)
set(evo_hold_schools "")
foreach(habitat meadow maze rift open)
    list(APPEND evo_hold_schools COMMAND kinetra_evo --habitat ${habitat}
        --hold-school ${CMAKE_CURRENT_SOURCE_DIR}/schools/${habitat}.school)
endforeach()
add_custom_target(kinetra_evo_hold_schools ${evo_hold_schools} USES_TERMINAL VERBATIM)
set(evo_open_world ${CMAKE_CURRENT_SOURCE_DIR}/worlds/open.world)
add_custom_target(kinetra_evo_found_open_world
    COMMAND kinetra_evo --graduates --habitat open --settle --seed 4 --seconds 600 --save-world ${evo_open_world}
    USES_TERMINAL VERBATIM)
add_custom_target(kinetra_evo_hold_open_hunter
    COMMAND kinetra_evo --seed 4 --hold-hunter ${CMAKE_CURRENT_SOURCE_DIR}/worlds/open.hunter
    USES_TERMINAL VERBATIM)
add_custom_target(kinetra_evo_advance_open_world
    COMMAND kinetra_evo --open-world --seconds 600 --admit-graduates --save-world ${evo_open_world}
    USES_TERMINAL VERBATIM)
kinetra_executable_icon(kinetra_evo)
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_evo_presentation src/presentation/births_deaths.cpp src/presentation/creature_files.cpp src/presentation/documentary_view.cpp src/presentation/end_screen.cpp src/presentation/hand_menu_view.cpp src/presentation/lab_view.cpp src/presentation/map.cpp src/presentation/newcomer_view.cpp src/presentation/presentation.cpp src/presentation/recording.cpp src/presentation/solid_cards.cpp
        src/presentation/rule_panel.cpp src/presentation/session.cpp src/presentation/statistics.cpp src/presentation/world_drawing.cpp)
    target_sources(kinetra_evo_presentation PRIVATE src/presentation/scene_recording.cpp)
    target_sources(kinetra_evo_presentation PRIVATE src/presentation/brain_graph.cpp src/presentation/brain_in_place.cpp src/presentation/creature_plate.cpp src/presentation/zoom_bar.cpp)
    target_link_libraries(kinetra_evo_presentation
        PUBLIC kinetra_evo_logic kinetra_lab kinetra_lab_storage Kinetra::Runtime PRIVATE kinetra_evo_saves Kinetra::Film)
    target_compile_definitions(kinetra_evo PRIVATE EVO_RUNTIME)
    target_link_libraries(kinetra_evo PRIVATE kinetra_evo_presentation)
    kinetra_lab_add_smoke(evo kinetra_evo --unschooled)
    kinetra_lab_add_smoke(evo-river kinetra_evo --graduates --one-founder --settle --habitat river --seed 42)
    if(BUILD_TESTING AND KINETRA_TEST_GRAPHICS)
        kinetra_lab_smoke_log(evo-record record_log)
        kinetra_lab_smoke_log(evo-open-world-hunter hunter_log)
        kinetra_lab_smoke_log(evo-load-world-no-hunter no_hunter_log)
        kinetra_lab_smoke_log(evo-observe observe_log)
        add_test(NAME kinetra_smoke:evo-observe COMMAND kinetra_evo --unschooled --frames 30 --data memory
            --observe ${CMAKE_CURRENT_BINARY_DIR}/observed-window ${observe_log})
        set_tests_properties(kinetra_smoke:evo-observe PROPERTIES LABELS "graphics;unit" TIMEOUT 120
            PASS_REGULAR_EXPRESSION "\nObserved 1 times in [^\n]*observed-window\n")
        add_test(NAME kinetra_smoke:evo-record COMMAND kinetra_evo --unschooled --seconds 6 --speed 4 --brain
            --record ${CMAKE_CURRENT_BINARY_DIR}/evo-smoke.gif ${record_log})
        set_tests_properties(kinetra_smoke:evo-record PROPERTIES LABELS "graphics;unit" TIMEOUT 120
            PASS_REGULAR_EXPRESSION "Filmed 31 frames")
        add_test(NAME kinetra_smoke:evo-open-world-hunter
            COMMAND kinetra_evo --open-world --data memory --frames 2 ${hunter_log})
        set_tests_properties(kinetra_smoke:evo-open-world-hunter PROPERTIES LABELS "graphics;unit" TIMEOUT 120
            PASS_REGULAR_EXPRESSION "Hand: HUNTERS releases the hunter stored with the release's world")
        add_test(NAME kinetra_smoke:evo-load-world-no-hunter
            COMMAND kinetra_evo --load-world ${CMAKE_CURRENT_SOURCE_DIR}/worlds/open.world --data memory --frames 2 ${no_hunter_log})
        set_tests_properties(kinetra_smoke:evo-load-world-no-hunter PROPERTIES LABELS "graphics;unit" TIMEOUT 120
            PASS_REGULAR_EXPRESSION "Hand: no HUNTERS, this world was stored without a hunter founder")
        kinetra_lab_smoke_log(evo-scene scene_log)
        add_test(NAME kinetra_smoke:evo-scene COMMAND ${CMAKE_COMMAND}
            "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DLOG=${scene_log}"
            "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/scene-window"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/scene_film.cmake")
        set_tests_properties(kinetra_smoke:evo-scene PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
        kinetra_lab_smoke_log(evo-send send_log)
        add_test(NAME kinetra_smoke:evo-send COMMAND ${CMAKE_COMMAND}
            "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" -DCASE=window "-DLOG=${send_log}"
            "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/newcomer-window"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/newcomer.cmake")
        set_tests_properties(kinetra_smoke:evo-send PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
    endif()
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_evo_explain_tests PREFIX kinetra_evo_explain
        SOURCES tests/creature_files_tests.cpp tests/hand_move_view_tests.cpp tests/documentary_view_tests.cpp tests/end_screen_tests.cpp tests/explain_tests.cpp tests/newcomer_view_tests.cpp tests/places_tests.cpp tests/pointing_tests.cpp tests/zoom_bar_tests.cpp LIBRARIES kinetra_evo_presentation kinetra_lab_testing)
    kinetra_lab_label_long(kinetra_evo_explain_tests kinetra_evo_explain --test-suite=long)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    find_package(SDL2 REQUIRED)
    kinetra_add_doctest(kinetra_evo_presentation_tests PREFIX kinetra_evo_graphics
        SOURCES tests/presentation_tests.cpp tests/scene_view_tests.cpp
        LIBRARIES kinetra_evo_presentation kinetra_lab_testing Kinetra::Film SDL2::SDL2
        LABELS graphics)
    kinetra_lab_label_long(kinetra_evo_presentation_tests kinetra_evo_graphics --test-suite=long)
    set(evo_cursor_lock "${CMAKE_CURRENT_BINARY_DIR}/kinetra_evo_presentation_tests_cursor.cmake")
    file(WRITE "${evo_cursor_lock}"
        "if(DEFINED kinetra_evo_presentation_tests_TESTS)\n"
        "  set_tests_properties(\${kinetra_evo_presentation_tests_TESTS} PROPERTIES RESOURCE_LOCK os_cursor)\n"
        "endif()\n")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${evo_cursor_lock}")
    add_test(NAME kinetra_evo_graphics_cursor_lock COMMAND ${CMAKE_COMMAND} "-DCTEST=${CMAKE_CTEST_COMMAND}"
        "-DBUILD_DIR=${CMAKE_BINARY_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cursor_lock.cmake")
    set_tests_properties(kinetra_evo_graphics_cursor_lock PROPERTIES LABELS "graphics;unit" TIMEOUT 60)
endif()
kinetra_lab_add_control_session(kinetra_evo_control_session kinetra_evo --unschooled --seed 7)
kinetra_lab_add_record_session(kinetra_evo_control_record_session kinetra_evo --unschooled --seed 7 --settle)
kinetra_lab_add_record_session(kinetra_evo_control_record_session:rules kinetra_evo --unschooled --night on
    SESSION "rule food 2.5|rule mutation 0.2|rule hunters 3|rule speed 8|hand food 1 1|hand hunters 0 0|run-to 600|do evo.sections.systems|set evo.systems.breed_and_die off|step 5|rule reset|run-to 700"
    PART 304 WHOLE 700)
kinetra_lab_add_record_session(kinetra_evo_control_record_session:open-world kinetra_evo --open-world
    SESSION "rule food 0|hand wood -19.4 9.3|step 5|hand hunters 24 1|run-to 36040" PART 36010 WHOLE 36040)
kinetra_lab_add_record_session(kinetra_evo_control_record_session:regions kinetra_evo --unschooled --settle
    --one-founder --habitat regions --start river
    SESSION "rule food 2.5|rule hunters 3|rule speed 8|hand food 8 1|run-to 600|rule reset|run-to 700"
    PART 304 WHOLE 700)
kinetra_lab_add_record_session(kinetra_evo_control_record_session:observed kinetra_evo --unschooled --seed 7
    --observe ${CMAKE_CURRENT_BINARY_DIR}/observed-session
    SESSION "rule food 2|run-to 60|do evo.menu.restart|run-to 90|rule reset|run-to 120" PART 40 WHOLE 120)
if(TEST kinetra_evo_control_record_session:observed)
    add_test(NAME kinetra_evo_control_observed_folders COMMAND ${CMAKE_COMMAND} -E rm -rf
        "${CMAKE_CURRENT_BINARY_DIR}/observed-session" "${CMAKE_CURRENT_BINARY_DIR}/observed-session-2")
    set_tests_properties(kinetra_evo_control_observed_folders PROPERTIES LABELS unit TIMEOUT 30
        FIXTURES_SETUP evo_observed_folders)
    set_tests_properties(kinetra_evo_control_record_session:observed PROPERTIES
        FIXTURES_REQUIRED evo_observed_folders FIXTURES_SETUP evo_observed_session)
    add_test(NAME kinetra_evo_control_observed COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:kinetra_evo>"
        "-DRECORD=${CMAKE_CURRENT_BINARY_DIR}/kinetra_evo_control_record_session:observed.run"
        "-DOBSERVED=${CMAKE_CURRENT_BINARY_DIR}/observed-session"
        "-DAGAIN=${CMAKE_CURRENT_BINARY_DIR}/observed-replay"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/observed_session.cmake")
    set_tests_properties(kinetra_evo_control_observed PROPERTIES LABELS unit TIMEOUT 120
        FIXTURES_REQUIRED evo_observed_session)
endif()
kinetra_lab_add_argument_check(kinetra_evo_arguments:replay-missing kinetra_evo
    "^Cannot read the run record " --replay no-such-file.run)
kinetra_lab_add_argument_check(kinetra_evo_arguments:replay-and-seed kinetra_evo
    "^--replay FILE takes its world from the record" --replay a.run --seed 3)
kinetra_lab_add_argument_check(kinetra_evo_arguments:to-without-replay kinetra_evo
    "^--to TICK is for --replay FILE" --to 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:control-port-and-seconds kinetra_evo
    "^--control-port and --replay run a world without a window" --control-port 0 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:control-port-text kinetra_evo
    "^Invalid control port: high" --control-port high)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seed-text kinetra_evo "^Invalid seed" --seed abc)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seconds-zero kinetra_evo "^Invalid seconds" --seconds 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:frames-zero kinetra_evo "^Invalid frame count" --frames 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:frames-and-seconds kinetra_evo
    "^--frames is for the window" --frames 5 --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:speed-without-record kinetra_evo
    "^--speed and --brain are for --record" --speed 4)
kinetra_lab_add_argument_check(kinetra_evo_arguments:save-without-seconds kinetra_evo
    "^--save \\[DIR\\] is for a run without a window" --save generations)
kinetra_lab_add_non_ascii_folder(kinetra_evo_arguments:save-non-ascii kinetra_evo --save evo-seed4-2s.evo OFF
    --unschooled --seed 4 --seconds 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:load-missing kinetra_evo
    "^Cannot read no-such-file.evo" --load no-such-file.evo --seconds 5)
if(BUILD_TESTING)
    add_test(NAME kinetra_evo_generations COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/generations"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/generations.cmake")
    set_tests_properties(kinetra_evo_generations PROPERTIES LABELS unit TIMEOUT 120)
    add_test(NAME kinetra_evo_duel COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/duel"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/duel.cmake")
    set_tests_properties(kinetra_evo_duel PROPERTIES LABELS unit TIMEOUT 120)
    foreach(newcomer_case walks-in graduates layers)
        add_test(NAME kinetra_evo_arguments:newcomer-${newcomer_case} COMMAND ${CMAKE_COMMAND}
            "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" -DCASE=${newcomer_case}
            "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/newcomer-${newcomer_case}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/newcomer.cmake")
        set_tests_properties(kinetra_evo_arguments:newcomer-${newcomer_case} PROPERTIES LABELS unit TIMEOUT 120)
    endforeach()
    add_test(NAME kinetra_evo_arguments:world COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/world"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/world.cmake")
    set_tests_properties(kinetra_evo_arguments:world PROPERTIES LABELS "unit;long" TIMEOUT 120)
    add_test(NAME kinetra_evo_arguments:mode-options COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/mode-options"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/mode_options.cmake")
    set_tests_properties(kinetra_evo_arguments:mode-options PROPERTIES LABELS unit TIMEOUT 300)
    add_test(NAME kinetra_evo_arguments:tournament COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/tournament"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/tournament.cmake")
    set_tests_properties(kinetra_evo_arguments:tournament PROPERTIES LABELS "unit;long" TIMEOUT 120)
    add_test(NAME kinetra_evo_arguments:hold-school COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/hold-school"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/hold_school.cmake")
    set_tests_properties(kinetra_evo_arguments:hold-school PROPERTIES LABELS "unit;long" TIMEOUT 120)
    add_test(NAME kinetra_evo_arguments:parents COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/parents"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/parents_options.cmake")
    set_tests_properties(kinetra_evo_arguments:parents PROPERTIES LABELS "unit;long" TIMEOUT 60)
    add_test(NAME kinetra_evo_arguments:stored-schools COMMAND kinetra_evo --stored-schools)
    set_tests_properties(kinetra_evo_arguments:stored-schools PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION
        "\n +meadow +8 +900 +48 [^\n]+\n +maze +8 +900 +48 [^\n]+\n +rift +8 +900 +48 [^\n]+\n +open +8 +900 +48 ")
    add_test(NAME kinetra_evo_arguments:stored-schools-exams COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" "-DSCHOOLS_DIR=${CMAKE_CURRENT_SOURCE_DIR}/schools"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/stored_schools.cmake")
    set_tests_properties(kinetra_evo_arguments:stored-schools-exams PROPERTIES LABELS unit TIMEOUT 30)
    add_test(NAME kinetra_evo_arguments:speed-table COMMAND kinetra_evo --speed-table --settle)
    set_tests_properties(kinetra_evo_arguments:speed-table PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "^--speed-table takes only --seed, --seconds, --brain-kind, --reward, --movement and --ecology\n$")
    add_test(NAME kinetra_evo_arguments:ecology-flow COMMAND kinetra_evo --unschooled --ecology flow --seconds 2)
    set_tests_properties(kinetra_evo_arguments:ecology-flow PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "Ecology: flow, a star and plants that bear the food\n +seconds +creatures ")
    add_test(NAME kinetra_evo_arguments:save-in-memory
        COMMAND kinetra_evo --unschooled --seconds 2 --save --save-world --data memory)
    set_tests_properties(kinetra_evo_arguments:save-in-memory PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION
        "\nStored 1 generations in memory, kept nothing past the run\nStored the world at tick [0-9]+ as evo/worlds/[0-9]+-[0-9]+-tick[0-9]+\\.world in memory, kept nothing past the run\n")
    add_test(NAME kinetra_evo_arguments:movement-default COMMAND kinetra_evo --unschooled --seconds 1)
    set_tests_properties(kinetra_evo_arguments:movement-default PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "(^|\n)Movement: bodies\n +seconds +creatures ")
    add_test(NAME kinetra_evo_arguments:movement-glide
        COMMAND kinetra_evo --unschooled --movement glide --seconds 1)
    set_tests_properties(kinetra_evo_arguments:movement-glide PROPERTIES LABELS unit TIMEOUT 30
        FAIL_REGULAR_EXPRESSION "Movement: bodies")
    add_test(NAME kinetra_evo_arguments:graduates COMMAND kinetra_evo --graduates --seconds 1)
    set_tests_properties(kinetra_evo_arguments:graduates PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION
        "^Graduates: 32 of the schools of the meadow \\(tribe 0\\), the maze \\(tribe 1\\), the rift \\(tribe 2\\) and the open world \\(tribe 3\\)\nMovement: bodies\n +seconds +creatures +meadow +maze +rift +open +food [^\n]+\n +0 +48 +12 +12 +12 +12 +160 ")
    add_test(NAME kinetra_evo_arguments:first-cart
        COMMAND kinetra_evo --settle --one-founder --graduates --seed 3 --seconds 440)
    set_tests_properties(kinetra_evo_arguments:first-cart PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION
        "\nTribe 0 found the wheel at ([0-9.]+) s\n(Tribe 0 [^\n]+\n)*First cart made at [0-9.]+ s\nLadder: CHILD ")
    add_test(NAME kinetra_evo_arguments:open-world COMMAND kinetra_evo --open-world --seconds 1)
    set_tests_properties(kinetra_evo_arguments:open-world PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION
        "^Loaded the open world of seed 4 at tick [0-9]+ with [0-9]+ creatures from this release\nMovement: bodies\n +seconds +creatures +meadow +maze +rift +open +food ")
    add_test(NAME kinetra_evo_arguments:open-world-options COMMAND kinetra_evo --open-world --seconds 1 --report 1
        --imitation --experience --no-bodies --body-drift 0.1 --temperament-drift 0.1 --evolve-mutation
        --brain-kind mind --reward 0.05 --movement body --ecology pieces --code --data memory --log-level info)
    set_tests_properties(kinetra_evo_arguments:open-world-options PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "Loaded the open world of seed ")
    add_test(NAME kinetra_evo_arguments:school-i4sim COMMAND kinetra_evo --school i4sim --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-i4sim PROPERTIES LABELS "unit;long" TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 +0 +0 +48 +160 ")
    add_test(NAME kinetra_evo_arguments:school-cells COMMAND kinetra_evo --school i4sim --school-cells 2 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-cells PROPERTIES LABELS "unit;long" TIMEOUT 60
        PASS_REGULAR_EXPRESSION "School: [0-9]+ lessons from i4sim, error")
    add_test(NAME kinetra_evo_arguments:school-boids COMMAND kinetra_evo --school demo --school-boids --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-boids PROPERTIES LABELS "unit;long" TIMEOUT 240
        PASS_REGULAR_EXPRESSION "School: 95143 lessons from Demo, error")
    add_test(NAME kinetra_evo_arguments:school-debug-layers
        COMMAND kinetra_evo --school i4sim --school-debug-layers --brain-kind mind --seconds 1)
    set_tests_properties(kinetra_evo_arguments:school-debug-layers PROPERTIES LABELS "unit;long" TIMEOUT 60
        PASS_REGULAR_EXPRESSION "School: [0-9]+ lessons from i4sim, error")
    add_test(NAME kinetra_evo_arguments:school-exam COMMAND kinetra_evo --school-exam 1 --school dotio)
    set_tests_properties(kinetra_evo_arguments:school-exam PROPERTIES LABELS "unit;long" TIMEOUT 300
        PASS_REGULAR_EXPRESSION "\nExam: the Dotio pupil of seed 1 on seeds 101 to 101: 0\\.0262, mean 0\\.0262\n")
    add_test(NAME kinetra_evo_arguments:school-exam-options COMMAND kinetra_evo --school-exam 1 --seed 3
        --school i4sim --school-cells 2 --school-boids --school-debug-layers --brain-kind mind)
    set_tests_properties(kinetra_evo_arguments:school-exam-options PROPERTIES LABELS "unit;long" TIMEOUT 300
        PASS_REGULAR_EXPRESSION "\nExam: the i4sim pupil of seed 3 on seeds 101 to 101: ")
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
kinetra_lab_add_argument_check(kinetra_evo_arguments:observe-film kinetra_evo
    "^--observe DIR observes a run, not a film" --observe observed --record film.gif)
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
    add_test(NAME kinetra_evo_arguments:hunters COMMAND kinetra_evo --unschooled --hunters random
        --hunter-count 5 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:hunters PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +53 +48 .* +5 +0 +[0-9]+ +1.00 +1.00\n")
endif()
kinetra_lab_add_argument_check(kinetra_evo_arguments:habitat-unknown kinetra_evo
    "^Unknown habitat desert: meadow, maze, rift, open, river or regions" --habitat desert --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:start-unknown kinetra_evo
    "^Unknown start desert: meadow, maze, rift or river" --habitat regions --start desert --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:start-without-regions kinetra_evo
    "^--start requires --habitat regions" --habitat river --start maze --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:regions-tournament kinetra_evo
    "^--tournament and --hold-school keep to the small habitats" --tournament a b c --habitat regions --seconds 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:regions-hold-school kinetra_evo
    "^--tournament and --hold-school keep to the small habitats" --habitat regions --hold-school school.txt
    --classes 1 --seconds 1 --exam-seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:start-with-open-world kinetra_evo
    "^--start founds a new world: not with --open-world" --open-world --start river --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:regions-flow kinetra_evo
    "^--habitat regions grows its food in pieces: leave --ecology flow out" --unschooled --habitat regions --ecology flow --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-open-world kinetra_evo
    "^--load-world and --open-world go on with a stored world" --open-world --seconds 5 --night on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-pack-open-world kinetra_evo
    "^--load-world and --open-world go on with a stored world" --open-world --seconds 5 --night-pack 3)
kinetra_lab_add_argument_check(kinetra_evo_arguments:no-across-open-world kinetra_evo
    "^--load-world and --open-world go on with a stored world" --open-world --seconds 5 --no-across)
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-cells-open-world kinetra_evo
    "^--load-world and --open-world go on with a stored world" --open-world --seconds 5 --school-cells 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-load-world kinetra_evo
    "^--load-world and --open-world go on with a stored world" --load-world x.world --seconds 5 --night on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --night on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:classes-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --classes 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:exam-seconds-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --exam-seconds 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-cells-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --school-cells 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-boids-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --school-boids)
kinetra_lab_add_argument_check(kinetra_evo_arguments:school-debug-layers-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --school-debug-layers)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-hold-hunter kinetra_evo
    "^--hold-hunter only takes --seed" --hold-hunter x.hunter --night on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-hold-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --night on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-school-exam kinetra_evo
    "^--school-exam only takes" --school-exam 2 --night on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:night-speed-table kinetra_evo
    "^--speed-table takes only" --speed-table --night on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:log-hold-hunter kinetra_evo
    "^--hold-hunter only takes --seed" --hold-hunter x.hunter --log-level debug)
kinetra_lab_add_argument_check(kinetra_evo_arguments:tools-need-rift kinetra_evo
    "^--tools requires --habitat rift" --tools --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:speed-zero kinetra_evo
    "^Invalid speed" --record film.gif --speed 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-without-seconds kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-record kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --record film.gif)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-scene kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --scene 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-frames kinetra_evo
    "^--frames is for the window and --seconds for a run without one" --scenes --seconds 5 --frames 5)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-report kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --report 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-save kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --save)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-save-world kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --save-world a.world)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-observe kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --observe observed)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-code kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --code)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-speed kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --speed 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scenes-and-brain kinetra_evo
    "^--scenes lists the scenes of a run without a window" --scenes --seconds 5 --brain)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scene-without-record kinetra_evo
    "^--scene K films one scene" --scene 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scene-and-speed kinetra_evo
    "^--scene K films one scene" --record film.gif --scene 1 --speed 2)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scene-and-brain kinetra_evo
    "^--scene K films one scene" --record film.gif --scene 1 --brain)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scene-zero kinetra_evo
    "^Invalid scene number: --scene takes one of --scenes, from 1" --record film.gif --scene 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scene-negative kinetra_evo
    "^Invalid scene number: --scene takes one of --scenes, from 1" --record film.gif --scene -1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:scene-text kinetra_evo
    "^Invalid scene number: --scene takes one of --scenes, from 1" --record film.gif --scene first)
if(BUILD_TESTING)
    add_test(NAME kinetra_evo_arguments:scenes COMMAND kinetra_evo --open-world --scenes --seconds 7)
    set_tests_properties(kinetra_evo_arguments:scenes PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "\n    1    36037      0\\.6        0\\.0   6\\.6  starved [^\n]* A grazer starves\\.\n    2    36068 [^\n]* birth [^\n]* A child is born\\.\n$")
endif()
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
kinetra_lab_add_argument_check(kinetra_evo_arguments:ground-unknown kinetra_evo
    "^Invalid ground" --unschooled --ground sand --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:ground-flow kinetra_evo
    "\n--ecology flow has a soil of its own: leave --ground out" --unschooled --ecology flow --ground on --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:ground-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --ground on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seasons-unknown kinetra_evo
    "^Invalid seasons" --unschooled --seasons summer --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seasons-flow kinetra_evo
    "\n--ecology flow has a day of its own: leave --seasons out" --unschooled --ecology flow --seasons on --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seasons-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --seasons on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:carcasses-unknown kinetra_evo
    "^Invalid carcasses" --unschooled --carcasses many --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:growth-unknown kinetra_evo
    "^Invalid growth" --unschooled --growth fast --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:carcasses-flow kinetra_evo
    "\n--ecology flow returns the dead to its own soil: leave --carcasses out" --unschooled --ecology flow --carcasses on --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:growth-flow kinetra_evo
    "\n--ecology flow knows no youth: leave --growth out" --unschooled --ecology flow --growth on --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:carcasses-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --carcasses on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:growth-school kinetra_evo
    "^--hold-school only takes" --hold-school x.school --growth on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:roads-unknown kinetra_evo
    "^Invalid roads" --unschooled --roads paved --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:roads-flow kinetra_evo
    "\n--ecology flow is stored without roads: leave --roads out" --unschooled --ecology flow --roads watch --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:roads-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --roads on)
kinetra_lab_add_argument_check(kinetra_evo_arguments:stores-unknown kinetra_evo
    "^Invalid stores" --unschooled --stores full --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:stores-flow kinetra_evo
    "\n--ecology flow is stored without stores: leave --stores out" --unschooled --settle --ecology flow --stores on --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:stores-settle kinetra_evo
    "^--stores on is for a world with camps: pass --settle" --unschooled --stores on --seconds 1)
kinetra_lab_add_argument_check(kinetra_evo_arguments:stores-tournament kinetra_evo
    "^--tournament only takes" --tournament a b c --seconds 5 --stores on)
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
    add_test(NAME kinetra_evo_arguments:no-bodies COMMAND kinetra_evo --unschooled --no-bodies --seconds 1)
    set_tests_properties(kinetra_evo_arguments:no-bodies PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 ")
    add_test(NAME kinetra_evo_arguments:body-drift COMMAND kinetra_evo --unschooled --body-drift 0.1 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:body-drift PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 ")
    add_test(NAME kinetra_evo_arguments:temperament-drift
        COMMAND kinetra_evo --unschooled --temperament-drift 0.1 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:temperament-drift PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +0 +48 ")
    add_test(NAME kinetra_evo_arguments:evolve-mutation
        COMMAND kinetra_evo --unschooled --evolve-mutation --seconds 1)
    set_tests_properties(kinetra_evo_arguments:evolve-mutation PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "mut rate +mut step\n +0 +48 .* +1.00 +1.00\n")
    add_test(NAME kinetra_evo_arguments:brain-kind COMMAND kinetra_evo --unschooled --brain-kind mind --seconds 1)
    set_tests_properties(kinetra_evo_arguments:brain-kind PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Brains: minds\n(.*\n)* +0 +48 ")
    add_test(NAME kinetra_evo_arguments:reward
        COMMAND kinetra_evo --unschooled --brain-kind mind --reward 0.05 --seconds 1)
    set_tests_properties(kinetra_evo_arguments:reward PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Brains: minds\nReward: rate 0.05\n(.*\n)* +0 +48 ")
    add_test(NAME kinetra_evo_arguments:no-bodies-school COMMAND kinetra_evo --hold-school x.school --no-bodies)
    set_tests_properties(kinetra_evo_arguments:no-bodies-school PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "^--hold-school only takes")
    add_test(NAME kinetra_evo_arguments:observe COMMAND kinetra_evo --unschooled --settle --seconds 65
        --observe ${CMAKE_CURRENT_BINARY_DIR}/observed)
    set_tests_properties(kinetra_evo_arguments:observe PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "\nObserved 2 times in [^\n]*observed\n")
    add_test(NAME kinetra_evo_arguments:patches COMMAND kinetra_evo --unschooled --patches --seconds 1)
    set_tests_properties(kinetra_evo_arguments:patches PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Food: in 3 patches\n[^\n]*\n +0 +48 +48 +0 +0 +160 ")
    add_test(NAME kinetra_evo_arguments:one-founder COMMAND kinetra_evo --unschooled --one-founder --seconds 2)
    set_tests_properties(kinetra_evo_arguments:one-founder PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Founders: one grazer, no rescue\nFood: 60 pieces at the start, 2 a second, at most 160\n.*\n +0 +1 +1 +0 +0 +60 [^\n]*\n +2 +[0-9]+ [^\n]* +0 +0 +0 +[0-9]+ +1.00 +1.00\n")
    add_test(NAME kinetra_evo_arguments:one-line-ladder
        COMMAND kinetra_evo --seed 1 --graduates --settle --one-founder --seconds 30)
    set_tests_properties(kinetra_evo_arguments:one-line-ladder PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "\nLadder: CHILD 5 s \\(gen 1\\), CAMP 28 s \\(gen 2\\), FIRE -, HUT -, FIELD -\n")
    add_test(NAME kinetra_evo_arguments:one-founder-regrowth COMMAND kinetra_evo --unschooled --one-founder --seconds 2)
    set_tests_properties(kinetra_evo_arguments:one-founder-regrowth PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +2 +1 +1 +0 +0 +64 ")
    add_test(NAME kinetra_evo_arguments:one-founder-food-limit COMMAND kinetra_evo --unschooled --one-founder
        --seed 1 --seconds 120 --report 60)
    set_tests_properties(kinetra_evo_arguments:one-founder-food-limit PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\n +60 +[0-9]+ +[0-9]+ +0 +0 +160 [^\n]*\n +120 +0 +0 +0 +0 +160 ")
    add_test(NAME kinetra_evo_arguments:one-founder-flow COMMAND kinetra_evo --unschooled --one-founder
        --ecology flow --seconds 1)
    set_tests_properties(kinetra_evo_arguments:one-founder-flow PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Founders: one grazer, no rescue\nFood: 60 pieces at the start\n")
    add_test(NAME kinetra_evo_arguments:one-founder-pace COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_evo>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/one_founder_pace.cmake")
    set_tests_properties(kinetra_evo_arguments:one-founder-pace PROPERTIES LABELS slow TIMEOUT 600)
    add_test(NAME kinetra_evo_arguments:regions COMMAND kinetra_evo --unschooled --one-founder --settle
        --habitat regions --start maze --seconds 2)
    set_tests_properties(kinetra_evo_arguments:regions PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "River: a narrow and a wide ford.*\nHabitat: regions\nStart: maze\n.*Ladder: [^\n]*ACROSS")
    add_test(NAME kinetra_evo_arguments:regions-start-in-meadow COMMAND kinetra_evo --unschooled --one-founder --settle
        --habitat regions --seconds 1)
    set_tests_properties(kinetra_evo_arguments:regions-start-in-meadow PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "\nHabitat: regions\nStart: meadow\n")
    add_test(NAME kinetra_evo_arguments:one-founder-hunters COMMAND kinetra_evo --unschooled --one-founder
        --hunters random --hunter-count 3 --seed 1 --seconds 120 --report 120)
    set_tests_properties(kinetra_evo_arguments:one-founder-hunters PROPERTIES LABELS unit TIMEOUT 60
        PASS_REGULAR_EXPRESSION "Founders: one grazer, no rescue\n.*\n +120 [^\n]* +[1-9][0-9]* +[0-9]+ +[0-9]+ +[0-9]+ +[0-9.]+ +[0-9.]+\n")
    add_test(NAME kinetra_evo_arguments:handicap COMMAND kinetra_evo --unschooled --handicap mute --seconds 2)
    set_tests_properties(kinetra_evo_arguments:handicap PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Handicap: every creature is mute\n.*\n +2 +[0-9]+ [^\n]* +0 +1.00 +1.00\n$")
    add_test(NAME kinetra_evo_arguments:settle COMMAND kinetra_evo --unschooled --settle --seconds 5)
    set_tests_properties(kinetra_evo_arguments:settle PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Settling: wood and stone appear.*\nSettling: [0-9]+ camps, [0-9]+ fires burning, [0-9]+ huts, [0-9]+ fields, [0-9]+ carts out, [0-9]+ kilns, [0-9]+ engines, [0-9]+ pieces of metal\nKnow-how: of [0-9]+ grazers [0-9]+ know fire, [0-9]+ building, [0-9]+ farming, [0-9]+ the wheel, [0-9]+ smelting, [0-9]+ the engine, [0-9]+ mining\nWork: [0-9]+ pieces gathered, [0-9]+ delivered, [^\n]*\nIndustry: [0-9]+ kilns built, [0-9]+ pieces of metal smelted, [0-9]+ engines made, [0-9]+ sowings by engines, [0-9]+ pieces of food lost to smoke\nDiligence: [^\n]*\nMining: [0-9]+ mines standing, [0-9]+ opened, [0-9]+ pieces of stone extracted\n")
    add_test(NAME kinetra_evo_arguments:crafts COMMAND kinetra_evo --unschooled --settle --crafts 1 --seconds 5)
    set_tests_properties(kinetra_evo_arguments:crafts PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Know-how: of [0-9]+ grazers [0-9]+ know fire\nWork: ")
    add_test(NAME kinetra_evo_arguments:diligence
        COMMAND kinetra_evo --unschooled --settle --diligence 0.4 --drift 0 --seconds 5)
    set_tests_properties(kinetra_evo_arguments:diligence PROPERTIES LABELS unit TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Diligence: 0.40 on average, from 0.40 to 0.40; founders have 0.40, and a child's differs by a step of 0.00")
endif()
