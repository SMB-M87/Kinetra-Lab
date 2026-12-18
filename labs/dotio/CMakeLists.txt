add_library(kinetra_dotio_logic
    src/ai/fuzzy.cpp
    src/ai/passing.cpp
    src/ai/pursuit_search.cpp
    src/ai/state.cpp
    src/application.cpp
    src/debug/menu.cpp
    src/debug/trails.cpp
    src/frame/snapshots.cpp
    src/frame/tick.cpp
    src/ai/wander.cpp
    src/difficulty.cpp
    src/entities/arrow.cpp
    src/entities/bolt.cpp
    src/entities/crates.cpp
    src/entities/enemy.cpp
    src/entities/moving_object.cpp
    src/entities/neighbors.cpp
    src/entities/physics_object.cpp
    src/entities/projectiles.cpp
    src/entities/player.cpp
    src/entities/static_object.cpp
    src/inspector.cpp
    src/navigation/cell.cpp
    src/navigation/explored.cpp
    src/navigation/grid.cpp
    src/navigation/route.cpp
    src/record.cpp
    src/simulation.cpp
    src/snapshot.cpp
)
target_compile_features(kinetra_dotio_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_dotio_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# kinetra_lab/debug.h is headless: the menu rows that every Lab application shares.
target_link_libraries(kinetra_dotio_logic PUBLIC Kinetra::Simulation kinetra_lab)
if(BUILD_TESTING)
    # Helpers of Dotio's own suites (dotio/testing/): hand-built worlds and the AI states.
    add_library(kinetra_dotio_testing INTERFACE)
    target_include_directories(kinetra_dotio_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_dotio_testing INTERFACE kinetra_dotio_logic kinetra_lab_testing)
    kinetra_add_doctest(kinetra_dotio_tests PREFIX kinetra_dotio
        SOURCES tests/dotio_tests.cpp tests/explored_tests.cpp tests/passing_tests.cpp tests/pursuit_search_tests.cpp
            tests/round_tests.cpp tests/game_over_tests.cpp
        LIBRARIES kinetra_dotio_testing nlohmann_json::nlohmann_json)
    # A scripted session of the agent channel (dotio/control.h, SMB-M87/Kinetra#425).
    kinetra_add_doctest(kinetra_dotio_control_tests PREFIX kinetra_dotio_control
        SOURCES tests/control_tests.cpp LIBRARIES kinetra_dotio_logic Kinetra::Control)
    # Dotio's record: which round beats it. Headless, like the rest of the logic's suites.
    kinetra_add_doctest(kinetra_dotio_snapshot_tests PREFIX kinetra_dotio_snapshot
        SOURCES tests/snapshot_tests.cpp LIBRARIES kinetra_dotio_logic)
    kinetra_add_doctest(kinetra_dotio_record_tests PREFIX kinetra_dotio_record
        SOURCES tests/record_tests.cpp LIBRARIES kinetra_dotio_logic)
    # Metamorphic relations on authored arenas: turned, moved and relabeled arenas give the same
    # arrivals and passing within a tolerance.
    kinetra_add_doctest(kinetra_dotio_metamorphic_tests PREFIX kinetra_dotio_metamorphic
        SOURCES tests/metamorphic_tests.cpp LIBRARIES kinetra_dotio_testing)
    # The time of a cornered enemy whose every shelter search fails. CTest runs it short, for
    # its check that the enemy stays in recovery.
    add_executable(kinetra_dotio_cornered_benchmark tests/cornered_benchmark.cpp)
    target_link_libraries(kinetra_dotio_cornered_benchmark PRIVATE kinetra_dotio_testing)
    add_test(NAME kinetra_dotio_cornered_smoke COMMAND kinetra_dotio_cornered_benchmark --updates 600)
    # Dotio's adapter for kinetra_bench (tools/bench): difficulties as scenarios, enemy tunings as
    # variants, one scripted game per run; tested here for its own small cases.
    add_library(kinetra_dotio_bench_adapter STATIC tests/bench_adapter.cpp)
    target_link_libraries(kinetra_dotio_bench_adapter
        PUBLIC kinetra_dotio_testing Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_dotio_bench_adapter_tests PREFIX kinetra_dotio_bench_adapter
        SOURCES tests/bench_adapter_tests.cpp LIBRARIES kinetra_dotio_bench_adapter nlohmann_json::nlohmann_json)
    target_compile_definitions(kinetra_dotio_bench_adapter_tests PRIVATE
        KINETRA_DOTIO_EXPERIMENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/experiments")
    # The speed floor of the pursuit search (#248): the levels 2 to 4 each keep half of level 0's
    # updates per second on Hard. A timing, so it runs alone and with the soak runs (main, Release).
    add_executable(kinetra_dotio_strength_speed tests/strength_speed.cpp)
    target_link_libraries(kinetra_dotio_strength_speed PRIVATE kinetra_dotio_bench_adapter)
    add_test(NAME kinetra_dotio_strength_speed COMMAND kinetra_dotio_strength_speed)
    set_tests_properties(kinetra_dotio_strength_speed PROPERTIES LABELS soak RUN_SERIAL TRUE TIMEOUT 300)
    # Seeded games through kinetra_bench: the smoke experiment twice, on two threads and on one,
    # equal; the soak experiment, 100,020 ticks per difficulty, for its checks alone.
    add_test(NAME kinetra_dotio_bench_smoke COMMAND ${CMAKE_COMMAND}
        "-DBENCH=$<TARGET_FILE:kinetra_bench>"
        "-DEXPERIMENT=${CMAKE_CURRENT_SOURCE_DIR}/experiments/smoke.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/bench-smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bench_smoke.cmake")
    set_tests_properties(kinetra_dotio_bench_smoke PROPERTIES LABELS unit)
    add_test(NAME kinetra_dotio_bench_soak
        COMMAND kinetra_bench run "${CMAKE_CURRENT_SOURCE_DIR}/experiments/soak.json")
    set_tests_properties(kinetra_dotio_bench_soak PROPERTIES LABELS soak TIMEOUT 600)
    # The standard experiment against its committed recording, so CI checks on Linux and on
    # Windows, with GCC and Clang, that every platform plays the recorded games. About 6 s in
    # Release and a minute in Debug, hence the soak label.
    add_test(NAME kinetra_dotio_bench_standard
        COMMAND kinetra_bench run "${CMAKE_CURRENT_SOURCE_DIR}/experiments/standard.json"
            --output "${CMAKE_CURRENT_BINARY_DIR}/bench-standard" --events
            --recorded "${CMAKE_CURRENT_SOURCE_DIR}/experiments/standard.recording.csv")
    set_tests_properties(kinetra_dotio_bench_standard PROPERTIES LABELS soak TIMEOUT 600
        PASS_REGULAR_EXPRESSION "Every run equals the recording")
endif()
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_dotio_presentation src/presentation/end_screen.cpp src/presentation/hud_file.cpp
        src/presentation/hud_grips.cpp src/presentation/map.cpp src/presentation/presentation.cpp
        src/presentation/record_file.cpp src/presentation/session.cpp
        src/presentation/settings_file.cpp)
    # kinetra_lab_storage: the files of Dotio's record, HUD places and settings (dotio/presentation/).
    target_link_libraries(kinetra_dotio_presentation
        PUBLIC kinetra_dotio_logic kinetra_lab kinetra_lab_storage Kinetra::Runtime)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    # The file of Dotio's record (presentation), with a store in memory, without a window.
    kinetra_add_doctest(kinetra_dotio_record_file_tests PREFIX kinetra_dotio_record_file
        SOURCES tests/record_file_tests.cpp LIBRARIES kinetra_dotio_presentation)
    # Dotio's saved difficulty (dotio/presentation/settings_file.h).
    kinetra_add_doctest(kinetra_dotio_settings_file_tests PREFIX kinetra_dotio_settings_file
        SOURCES tests/settings_file_tests.cpp LIBRARIES kinetra_dotio_presentation)
    # The end of a round without a window (dotio/presentation/end_screen.h): the card, the
    # slow-down, and Application::run_factor that the slow-down feeds (#476).
    kinetra_add_doctest(kinetra_dotio_end_screen_tests PREFIX kinetra_dotio_end_screen
        SOURCES tests/end_screen_tests.cpp LIBRARIES kinetra_dotio_presentation)
    # Dotio's saved HUD places (dotio/presentation/hud_file.h).
    kinetra_add_doctest(kinetra_dotio_hud_file_tests PREFIX kinetra_dotio_hud_file
        SOURCES tests/hud_file_tests.cpp LIBRARIES kinetra_dotio_presentation nlohmann_json::nlohmann_json)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    # The explain cards (README, "On screen"): nothing on screen without a card, every AI state's
    # card, a first start without a tour, and the debug menu's cards. Needs the presentation library,
    # not a window.
    kinetra_add_doctest(kinetra_dotio_explain_tests PREFIX kinetra_dotio_explain
        SOURCES tests/explain_tests.cpp tests/map_tests.cpp LIBRARIES kinetra_dotio_presentation)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    kinetra_add_doctest(kinetra_dotio_presentation_tests PREFIX kinetra_dotio_graphics
        SOURCES tests/presentation_tests.cpp LIBRARIES kinetra_dotio_presentation kinetra_dotio_testing
        LABELS graphics)
endif()
# A build without the runtime (the `headless` preset) has Dotio too, as i4sim and Evo: its runs
# without a window, `--inspect` and the agent channel (`--control-port`, kinetra_lab/control.h).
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
    # The run log of an `--inspect` run: enemy 0-1 is absent at the first tick and comes at
    # tick 123, each logged once (SMB-M87/Kinetra#402).
    add_test(NAME kinetra_dotio_arguments:inspect-log COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_dotio>" "-DLAB=dotio" "-DSEED=42" "-DTICKS=300"
        "-DARGS=--inspect;0-1" "-DEXPECTED=enemy absent@1;enemy present@123"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/inspect-log"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspect_log.cmake")
    set_tests_properties(kinetra_dotio_arguments:inspect-log PROPERTIES LABELS unit TIMEOUT 120)
endif()
# Window-free: a number that is not one stops kinetra_dotio with its own words.
kinetra_lab_add_argument_check(kinetra_dotio_arguments:frames-text kinetra_dotio
    "^Invalid frame count" --frames abc)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:frames-zero kinetra_dotio
    "^Invalid frame count" --frames 0)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:seed-text kinetra_dotio
    "^Invalid seed" --seed abc)
# The agent channel's flag (kinetra_lab/control.h): a port that is none, and a run it does not drive.
kinetra_lab_add_argument_check(kinetra_dotio_arguments:control-port-text kinetra_dotio
    "^Invalid control port: 70000" --control-port 70000)
kinetra_lab_add_argument_check(kinetra_dotio_arguments:control-port-frames kinetra_dotio
    "^--control-port runs without a window" --control-port 0 --frames 3)
# The executable under the flag, driven over its socket (`step 1`, `quit`, exit 0).
kinetra_lab_add_control_session(kinetra_dotio_control_session kinetra_dotio --seed 7)
# std::stoull wrapped this one around to seed 1.
kinetra_lab_add_argument_check(kinetra_dotio_arguments:seed-negative kinetra_dotio
    "^Invalid seed" --seed -18446744073709551615)
if(KINETRA_BUILD_RUNTIME)
    # Dotio has difficulties and no scene files (#941): --scene is no option.
    kinetra_lab_add_argument_check(kinetra_dotio_arguments:no-scene kinetra_dotio
        "^Usage: kinetra_dotio" --scene swarm.json)
    kinetra_lab_add_argument_check(kinetra_dotio_arguments:difficulty-unknown kinetra_dotio
        "easy, medium, hard or legendary" --difficulty epic)
    kinetra_lab_add_smoke(dotio kinetra_dotio --difficulty medium --seed 42)
    # A data folder named outside ASCII gets the last difficulty (#925).
    kinetra_lab_add_non_ascii_folder(kinetra_smoke:dotio-data-non-ascii kinetra_dotio --data dotio/settings.json ON
        --difficulty hard --seed 42 --frames 30)
    kinetra_lab_add_smoke(dotio-legendary kinetra_dotio --difficulty legendary --seed 42)
endif()
