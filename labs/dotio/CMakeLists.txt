add_library(kinetra_dotio_logic
    src/ai/ally_state.cpp
    src/ai/fuzzy.cpp
    src/ai/passing.cpp
    src/ai/pursuit_search.cpp
    src/ai/state.cpp
    src/application.cpp
    src/debug/menu.cpp
    src/debug/trails.cpp
    src/frame/arrivals.cpp
    src/frame/snapshots.cpp
    src/frame/tick.cpp
    src/ai/wander.cpp
    src/difficulty.cpp
    src/entities/ally.cpp
    src/entities/arrow.cpp
    src/entities/bolt.cpp
    src/entities/cages.cpp
    src/entities/crates.cpp
    src/entities/enemy.cpp
    src/entities/hunts.cpp
    src/entities/moving_object.cpp
    src/entities/neighbors.cpp
    src/entities/physics_object.cpp
    src/entities/pickups.cpp
    src/entities/projectiles.cpp
    src/entities/player.cpp
    src/entities/static_object.cpp
    src/inspector.cpp
    src/killcam.cpp
    src/moments.cpp
    src/navigation/cell.cpp
    src/navigation/explored.cpp
    src/navigation/grid.cpp
    src/navigation/route.cpp
    src/picking.cpp
    src/record.cpp
    src/simulation.cpp
    src/snapshot.cpp
)
target_compile_features(kinetra_dotio_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_dotio_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_dotio_logic PUBLIC Kinetra::Simulation kinetra_lab)
add_library(kinetra_dotio_replay src/ghost.cpp src/replay.cpp)
target_link_libraries(kinetra_dotio_replay PUBLIC kinetra_dotio_logic Kinetra::Control)
set(DOTIO_COMMITTED_WEIGHTS "")
foreach(difficulty easy medium hard legendary)
    file(READ agent/weights-${difficulty}.json weights_text)
    string(APPEND DOTIO_COMMITTED_WEIGHTS "        R\"weights(${weights_text})weights\",\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS agent/weights-${difficulty}.json)
endforeach()
configure_file(src/agent/committed_weights.cpp.in committed_weights.cpp @ONLY)
file(READ agent/check.jsonl DOTIO_COMMITTED_CHECK)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS agent/check.jsonl)
configure_file(src/agent/committed_check.cpp.in committed_check.cpp @ONLY)
add_library(kinetra_dotio_agent_logic src/agent/episode.cpp src/agent/lookahead.cpp src/agent/policies.cpp src/agent/training.cpp
    src/agent/check.cpp ${CMAKE_CURRENT_BINARY_DIR}/committed_weights.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/committed_check.cpp)
target_link_libraries(kinetra_dotio_agent_logic PUBLIC kinetra_dotio_replay Kinetra::Control PRIVATE Kinetra::Experiment)
add_executable(kinetra_dotio_agent src/agent/main.cpp)
target_link_libraries(kinetra_dotio_agent PRIVATE kinetra_dotio_agent_logic kinetra_lab_storage)
add_executable(kinetra_dotio_agent_train src/agent/train_main.cpp)
target_link_libraries(kinetra_dotio_agent_train PRIVATE kinetra_dotio_agent_logic kinetra_lab_storage)
add_executable(kinetra_dotio_agent_check src/agent/check_main.cpp)
target_link_libraries(kinetra_dotio_agent_check PRIVATE kinetra_dotio_agent_logic)
if(EMSCRIPTEN)
    target_link_options(kinetra_dotio_agent_check PRIVATE "-sEXIT_RUNTIME=1")
endif()
if(BUILD_TESTING)
    add_library(kinetra_dotio_testing INTERFACE)
    target_include_directories(kinetra_dotio_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_dotio_testing INTERFACE kinetra_dotio_logic kinetra_lab_testing)
    kinetra_add_doctest(kinetra_dotio_tests PREFIX kinetra_dotio
        SOURCES tests/dotio_tests.cpp tests/explored_tests.cpp tests/passing_tests.cpp tests/pursuit_search_tests.cpp
            tests/round_tests.cpp tests/game_over_tests.cpp tests/spawn_room_tests.cpp
            tests/picking_tests.cpp tests/pickups_tests.cpp tests/elites_tests.cpp tests/allies_tests.cpp
            tests/hunter_tests.cpp
        LIBRARIES kinetra_dotio_testing nlohmann_json::nlohmann_json)
    kinetra_lab_label_long(kinetra_dotio_tests kinetra_dotio --test-suite=long)
    kinetra_add_doctest(kinetra_dotio_control_tests PREFIX kinetra_dotio_control
        SOURCES tests/control_tests.cpp
        LIBRARIES kinetra_dotio_logic kinetra_dotio_testing Kinetra::Control)
    kinetra_lab_label_long(kinetra_dotio_control_tests kinetra_dotio_control --test-suite=long)
    kinetra_add_doctest(kinetra_dotio_agent_tests PREFIX kinetra_dotio_agent
        SOURCES tests/agent_tests.cpp LIBRARIES kinetra_dotio_agent_logic kinetra_lab)
    kinetra_lab_label_long(kinetra_dotio_agent_tests kinetra_dotio_agent --test-suite=long)
    target_compile_definitions(kinetra_dotio_agent_tests PRIVATE
        DOTIO_AGENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/agent")
    add_test(NAME kinetra_dotio_agent_smoke COMMAND ${CMAKE_COMMAND}
        "-DAGENT=$<TARGET_FILE:kinetra_dotio_agent>" "-DDOTIO=$<TARGET_FILE:kinetra_dotio>"
        "-DTRAIN=$<TARGET_FILE:kinetra_dotio_agent_train>"
        "-DWEIGHTS=${CMAKE_CURRENT_SOURCE_DIR}/agent/weights-legendary.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/agent-smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/agent_smoke.cmake")
    set_tests_properties(kinetra_dotio_agent_smoke PROPERTIES LABELS "unit;long" TIMEOUT 300)
    add_test(NAME kinetra_dotio_agent_check COMMAND kinetra_dotio_agent_check)
    set_tests_properties(kinetra_dotio_agent_check PROPERTIES LABELS "unit;long" TIMEOUT 300
        PASS_REGULAR_EXPRESSION "equal to the recorded table")
    kinetra_add_doctest(kinetra_dotio_snapshot_tests PREFIX kinetra_dotio_snapshot
        SOURCES tests/snapshot_tests.cpp tests/killcam_tests.cpp
        LIBRARIES kinetra_dotio_logic kinetra_dotio_testing)
    kinetra_lab_label_long(kinetra_dotio_snapshot_tests kinetra_dotio_snapshot --test-suite=long)
    kinetra_add_doctest(kinetra_dotio_record_tests PREFIX kinetra_dotio_record
        SOURCES tests/record_tests.cpp LIBRARIES kinetra_dotio_logic)
    kinetra_add_doctest(kinetra_dotio_replay_tests PREFIX kinetra_dotio_replay
        SOURCES tests/replay_tests.cpp LIBRARIES kinetra_dotio_replay)
    kinetra_lab_label_long(kinetra_dotio_replay_tests kinetra_dotio_replay --test-suite=long)
    target_compile_definitions(kinetra_dotio_replay_tests PRIVATE
        DOTIO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    kinetra_add_doctest(kinetra_dotio_ghost_tests PREFIX kinetra_dotio_ghost
        SOURCES tests/ghost_tests.cpp LIBRARIES kinetra_dotio_replay)
    kinetra_lab_label_long(kinetra_dotio_ghost_tests kinetra_dotio_ghost --test-suite=long)
    kinetra_add_doctest(kinetra_dotio_metamorphic_tests PREFIX kinetra_dotio_metamorphic
        SOURCES tests/metamorphic_tests.cpp LIBRARIES kinetra_dotio_testing LABELS long)
    add_executable(kinetra_dotio_cornered_benchmark tests/cornered_benchmark.cpp)
    target_link_libraries(kinetra_dotio_cornered_benchmark PRIVATE kinetra_dotio_testing)
    add_test(NAME kinetra_dotio_cornered_smoke COMMAND kinetra_dotio_cornered_benchmark --updates 600)
    add_library(kinetra_dotio_bench_adapter STATIC tests/bench_adapter.cpp)
    target_link_libraries(kinetra_dotio_bench_adapter
        PUBLIC kinetra_dotio_testing Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_dotio_bench_adapter_tests PREFIX kinetra_dotio_bench_adapter
        SOURCES tests/bench_adapter_tests.cpp LIBRARIES kinetra_dotio_bench_adapter nlohmann_json::nlohmann_json)
    kinetra_lab_label_long(kinetra_dotio_bench_adapter_tests kinetra_dotio_bench_adapter --test-suite=long)
    target_compile_definitions(kinetra_dotio_bench_adapter_tests PRIVATE
        KINETRA_DOTIO_EXPERIMENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/experiments")
    add_executable(kinetra_dotio_strength_speed tests/strength_speed.cpp)
    target_link_libraries(kinetra_dotio_strength_speed PRIVATE kinetra_dotio_bench_adapter)
    add_test(NAME kinetra_dotio_strength_speed COMMAND kinetra_dotio_strength_speed)
    set_tests_properties(kinetra_dotio_strength_speed PROPERTIES LABELS soak RUN_SERIAL TRUE TIMEOUT 300)
    add_test(NAME kinetra_dotio_bench_smoke COMMAND ${CMAKE_COMMAND}
        "-DBENCH=$<TARGET_FILE:kinetra_bench>"
        "-DEXPERIMENT=${CMAKE_CURRENT_SOURCE_DIR}/experiments/smoke.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/bench-smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bench_smoke.cmake")
    set_tests_properties(kinetra_dotio_bench_smoke PROPERTIES LABELS "unit;long")
    add_test(NAME kinetra_dotio_bench_soak
        COMMAND kinetra_bench run "${CMAKE_CURRENT_SOURCE_DIR}/experiments/soak.json")
    set_tests_properties(kinetra_dotio_bench_soak PROPERTIES LABELS soak TIMEOUT 600)
    add_test(NAME kinetra_dotio_bench_standard
        COMMAND kinetra_bench run "${CMAKE_CURRENT_SOURCE_DIR}/experiments/standard.json"
            --output "${CMAKE_CURRENT_BINARY_DIR}/bench-standard" --events
            --recorded "${CMAKE_CURRENT_SOURCE_DIR}/experiments/standard.recording.csv")
    set_tests_properties(kinetra_dotio_bench_standard PROPERTIES LABELS soak TIMEOUT 600
        PASS_REGULAR_EXPRESSION "Every run equals the recording")
endif()
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_dotio_presentation src/presentation/end_screen.cpp src/presentation/feedback.cpp
        src/presentation/ghost_view.cpp src/presentation/hud_file.cpp
        src/presentation/hunter_view.cpp
        src/presentation/hud_grips.cpp src/presentation/map.cpp src/presentation/plan_layer.cpp
        src/presentation/presentation.cpp
        src/presentation/record_file.cpp src/presentation/replay_file.cpp src/presentation/replay_studio.cpp
        src/presentation/scripted_player.cpp src/presentation/session.cpp
        src/presentation/settings_file.cpp)
    target_link_libraries(kinetra_dotio_presentation
        PUBLIC kinetra_dotio_logic kinetra_dotio_replay kinetra_lab kinetra_lab_storage Kinetra::Runtime)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_dotio_record_file_tests PREFIX kinetra_dotio_record_file
        SOURCES tests/record_file_tests.cpp LIBRARIES kinetra_dotio_presentation)
    kinetra_add_doctest(kinetra_dotio_replay_file_tests PREFIX kinetra_dotio_replay_file
        SOURCES tests/replay_file_tests.cpp LIBRARIES kinetra_dotio_presentation)
    target_compile_definitions(kinetra_dotio_replay_file_tests PRIVATE
        DOTIO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    kinetra_add_doctest(kinetra_dotio_replay_studio_tests PREFIX kinetra_dotio_replay_studio
        SOURCES tests/replay_studio_tests.cpp LIBRARIES kinetra_dotio_presentation kinetra_lab_testing)
    kinetra_lab_label_long(kinetra_dotio_replay_studio_tests kinetra_dotio_replay_studio --test-suite=long)
    target_compile_definitions(kinetra_dotio_replay_studio_tests PRIVATE
        DOTIO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    kinetra_add_doctest(kinetra_dotio_ghost_session_tests PREFIX kinetra_dotio_ghost_session
        SOURCES tests/ghost_session_tests.cpp LIBRARIES kinetra_dotio_presentation kinetra_lab_testing)
    kinetra_lab_label_long(kinetra_dotio_ghost_session_tests kinetra_dotio_ghost_session --test-suite=long)
    target_compile_definitions(kinetra_dotio_ghost_session_tests PRIVATE
        DOTIO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    kinetra_add_doctest(kinetra_dotio_settings_file_tests PREFIX kinetra_dotio_settings_file
        SOURCES tests/settings_file_tests.cpp LIBRARIES kinetra_dotio_presentation)
    kinetra_add_doctest(kinetra_dotio_feedback_tests PREFIX kinetra_dotio_feedback
        SOURCES tests/feedback_tests.cpp LIBRARIES kinetra_dotio_presentation kinetra_dotio_testing)
    kinetra_add_doctest(kinetra_dotio_end_screen_tests PREFIX kinetra_dotio_end_screen
        SOURCES tests/end_screen_tests.cpp LIBRARIES kinetra_dotio_presentation)
    kinetra_add_doctest(kinetra_dotio_scripted_player_tests PREFIX kinetra_dotio_scripted_player
        SOURCES tests/scripted_player_tests.cpp LIBRARIES kinetra_dotio_presentation)
    kinetra_lab_label_long(kinetra_dotio_scripted_player_tests kinetra_dotio_scripted_player --test-suite=long)
    kinetra_add_doctest(kinetra_dotio_hud_file_tests PREFIX kinetra_dotio_hud_file
        SOURCES tests/hud_file_tests.cpp LIBRARIES kinetra_dotio_presentation kinetra_lab_testing nlohmann_json::nlohmann_json)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_dotio_explain_tests PREFIX kinetra_dotio_explain
        SOURCES tests/explain_tests.cpp tests/map_tests.cpp
        LIBRARIES kinetra_dotio_presentation kinetra_dotio_testing kinetra_lab_testing)
    kinetra_lab_label_long(kinetra_dotio_explain_tests kinetra_dotio_explain --test-suite=long)
    target_compile_definitions(kinetra_dotio_explain_tests PRIVATE
        DOTIO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    kinetra_add_doctest(kinetra_dotio_presentation_tests PREFIX kinetra_dotio_graphics
        SOURCES tests/presentation_tests.cpp tests/scene_view_tests.cpp
        LIBRARIES kinetra_dotio_presentation kinetra_dotio_testing
        LABELS graphics)
endif()
add_executable(kinetra_dotio src/main.cpp)
target_link_libraries(kinetra_dotio PRIVATE kinetra_dotio_logic kinetra_lab_storage Kinetra::Control
    nlohmann_json::nlohmann_json)
kinetra_executable_icon(kinetra_dotio)
if(KINETRA_BUILD_RUNTIME)
    target_compile_definitions(kinetra_dotio PRIVATE DOTIO_RUNTIME)
    target_link_libraries(kinetra_dotio PRIVATE kinetra_dotio_presentation)
endif()
if(BUILD_TESTING)
    add_test(NAME kinetra_dotio_inspector_trace COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_dotio>"
        "-DARGS=--seed;42;--ticks;300;--inspect;0-1"
        "-DORACLE=$<TARGET_FILE:kinetra_dotio_tests>"
        "-DORACLE_CASE=fixed-cadence Dotio snapshots for the inspector trace"
        "-DTICKS=300" "-DEXPECTED=STATE FORCE" "-DFIRST_EXPECTED=groups\":null"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspector_trace.cmake")
    add_test(NAME kinetra_dotio_inspector_trace_generation COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_dotio>"
        "-DARGS=--seed;42;--ticks;300;--inspect;0-2"
        "-DTICKS=300" "-DEXPECTED=ENEMY 0-2" "-DALL_ABSENT=ON"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspector_trace.cmake")
    add_test(NAME kinetra_dotio_arguments:inspect-log COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_dotio>" "-DLAB=dotio" "-DSEED=42" "-DTICKS=300"
        "-DARGS=--inspect;0-1" "-DEXPECTED=enemy absent@1;enemy present@123"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/inspect-log"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspect_log.cmake")
    set_tests_properties(kinetra_dotio_arguments:inspect-log PROPERTIES LABELS unit TIMEOUT 120)
endif()
kinetra_lab_add_argument_check(kinetra_dotio_arguments:frames-text kinetra_dotio
    "^Invalid frame count" --frames abc)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:frames-zero kinetra_dotio
    "^Invalid frame count" --frames 0)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:seed-text kinetra_dotio
    "^Invalid seed" --seed abc)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:control-port-text kinetra_dotio
    "^Invalid control port: 70000" --control-port 70000)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:control-port-frames kinetra_dotio
    "^--control-port runs without a window" --control-port 0 --frames 3)
kinetra_lab_add_control_session(kinetra_dotio_control_session kinetra_dotio --seed 7)
kinetra_lab_add_record_session(kinetra_dotio_control_record_session kinetra_dotio --seed 7)
kinetra_lab_add_record_session(kinetra_dotio_control_record_session:slow kinetra_dotio --seed 7
    SESSION "set dotio.simulation.ups 30|step 5|run-to 30|pause|step 10|run-to 60" PART 40 WHOLE 60)
kinetra_lab_add_record_session(kinetra_dotio_control_record_session:steer kinetra_dotio --seed 7 --difficulty legendary
    SESSION "pause|view 1280 720|go 0.6 -0.8|shoot 3.5 2|step 30|go -1 0|cease|run-to 60" PART 40 WHOLE 60)
kinetra_lab_add_replay(kinetra_dotio_control_replay:hard-11 kinetra_dotio labs/dotio/tests/records/hard-11.run 200)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:replay-missing kinetra_dotio
    "Cannot read the run record" --replay missing.run)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:replay-difficulty kinetra_dotio
    "--replay FILE takes its seed and difficulty from the record"
    --replay ${CMAKE_CURRENT_SOURCE_DIR}/tests/records/hard-11.run --difficulty easy)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:seed-negative kinetra_dotio
    "^Invalid seed" --seed -18446744073709551615)
if(KINETRA_BUILD_RUNTIME)
    kinetra_lab_add_argument_check(kinetra_dotio_arguments:no-scene kinetra_dotio
        "^Usage: kinetra_dotio" --scene swarm.json)
    kinetra_lab_add_argument_check(kinetra_dotio_arguments:difficulty-unknown kinetra_dotio
        "easy, medium, hard or legendary" --difficulty epic)
    kinetra_lab_add_smoke(dotio kinetra_dotio --difficulty medium --seed 42)
    kinetra_lab_add_non_ascii_folder(kinetra_smoke:dotio-data-non-ascii kinetra_dotio --data dotio/settings.json ON
        --difficulty hard --seed 42 --frames 30)
    kinetra_lab_add_smoke(dotio-legendary kinetra_dotio --difficulty legendary --seed 42)
endif()
