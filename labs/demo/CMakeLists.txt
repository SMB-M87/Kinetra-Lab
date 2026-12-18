add_library(kinetra_demo_logic
    src/application.cpp src/debug/choices.cpp src/debug/menu.cpp src/debug/trails.cpp src/frame/snapshots.cpp src/input/mapping.cpp src/scenario.cpp src/simulation.cpp src/snapshot.cpp
    src/world/agent.cpp src/world/body_store.cpp src/world/inspector.cpp src/world/passing_adapter.cpp src/world/player_walker.cpp src/world/population.cpp src/world/scenarios.cpp src/world/scene_layout.cpp src/world/selection.cpp src/world/showcase.cpp src/world/showcase_legs.cpp src/world/showcase_runner.cpp src/world/showcase_scripts.cpp
    src/world/terrain.cpp src/world/terrain_streamer.cpp src/world/tick.cpp src/world/flow_fields.cpp
    src/world/tuning.cpp)
target_include_directories(kinetra_demo_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# kinetra_lab/debug.h is headless: the menu rows that every Lab application shares.
target_link_libraries(kinetra_demo_logic PUBLIC Kinetra::Simulation kinetra_lab)
target_compile_features(kinetra_demo_logic PUBLIC cxx_std_20)
if(BUILD_TESTING)
    # Helpers of Demo's own suites (demo/testing/scenes.h): the tick, the session's camera,
    # a hand-built arena, the crowd invariants and the comparison with a recorded line.
    add_library(kinetra_demo_testing INTERFACE)
    target_include_directories(kinetra_demo_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_demo_testing INTERFACE kinetra_demo_logic kinetra_lab_testing)
    # Sustained crowd tests, labelled soak so quick runs can exclude them.
    kinetra_add_doctest(kinetra_demo_crowd_tests PREFIX kinetra_demo_crowd
        SOURCES tests/crowd_stability_tests.cpp LIBRARIES kinetra_demo_testing
        LABELS soak TIMEOUT 900)
    kinetra_add_doctest(kinetra_demo_crowd_characterization_tests PREFIX kinetra_demo_crowd_characterization
        SOURCES tests/crowd_characterization_tests.cpp LIBRARIES kinetra_demo_testing)
    # The authored scenarios, legacy steering, passing and the player's route, recorded.
    kinetra_add_doctest(kinetra_demo_characterization_tests PREFIX kinetra_demo_characterization
        SOURCES tests/scene_characterization_tests.cpp LIBRARIES kinetra_demo_testing)
    kinetra_add_doctest(kinetra_demo_passing_tests PREFIX kinetra_demo_passing
        SOURCES tests/passing_tests.cpp LIBRARIES kinetra_demo_testing)
    # Metamorphic relations on arranged scenes: turned, moved and reordered scenes give the same
    # arrivals and passing within a tolerance.
    kinetra_add_doctest(kinetra_demo_metamorphic_tests PREFIX kinetra_demo_metamorphic
        SOURCES tests/metamorphic_tests.cpp LIBRARIES kinetra_demo_testing)
    kinetra_add_doctest(kinetra_demo_snapshot_tests PREFIX kinetra_demo_snapshot
        SOURCES tests/snapshot_tests.cpp LIBRARIES kinetra_demo_testing)
    kinetra_add_doctest(kinetra_demo_terrain_tests PREFIX kinetra_demo_terrain
        SOURCES tests/terrain_tests.cpp LIBRARIES kinetra_demo_logic)
    kinetra_add_doctest(kinetra_demo_tests PREFIX kinetra_demo
        SOURCES tests/application_tests.cpp tests/debug_menu_tests.cpp tests/scenario_tests.cpp
            tests/showcase_tests.cpp tests/world_classes_tests.cpp
        LIBRARIES kinetra_demo_testing kinetra_lab nlohmann_json::nlohmann_json)
    # A scripted session of the agent channel (demo/control.h, SMB-M87/Kinetra#425).
    kinetra_add_doctest(kinetra_demo_control_tests PREFIX kinetra_demo_control
        SOURCES tests/control_tests.cpp LIBRARIES kinetra_demo_logic Kinetra::Control)
    # Demo's adapter for kinetra_bench (tools/bench): showcases and Terrain as scenarios, motion
    # models as variants, one headless run per seed; tested here for its own small cases.
    add_library(kinetra_demo_bench_adapter STATIC tests/bench_adapter.cpp)
    target_link_libraries(kinetra_demo_bench_adapter
        PUBLIC kinetra_demo_testing Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_demo_bench_adapter_tests PREFIX kinetra_demo_bench_adapter
        SOURCES tests/bench_adapter_tests.cpp LIBRARIES kinetra_demo_bench_adapter nlohmann_json::nlohmann_json)
    target_compile_definitions(kinetra_demo_bench_adapter_tests PRIVATE
        KINETRA_DEMO_EXPERIMENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/experiments")
    # Seeded runs through kinetra_bench: the smoke experiment twice, on two threads and on one,
    # equal; the comparison smoke experiment by Demo's objective, and two outputs of it compared;
    # the convergence smoke experiment, an A/A under the convergence gates.
    add_test(NAME kinetra_demo_bench_smoke COMMAND ${CMAKE_COMMAND}
        "-DBENCH=$<TARGET_FILE:kinetra_bench>"
        "-DEXPERIMENT=${CMAKE_CURRENT_SOURCE_DIR}/experiments/smoke.json"
        "-DCOMPARISON=${CMAKE_CURRENT_SOURCE_DIR}/experiments/comparison-smoke.json"
        "-DCONVERGENCE=${CMAKE_CURRENT_SOURCE_DIR}/experiments/convergence-smoke.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/bench-smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bench_smoke.cmake")
    set_tests_properties(kinetra_demo_bench_smoke PROPERTIES LABELS unit)
endif()
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_demo_presentation src/presentation/renderer.cpp src/presentation/scene_file.cpp
        src/presentation/session.cpp)
    # kinetra_lab_storage: the run's store in the guide's memory (kinetra_lab/guide.h), and the
    # scene file's envelope (kinetra_lab/scene_file.h).
    target_link_libraries(kinetra_demo_presentation
        PUBLIC kinetra_demo_logic kinetra_lab kinetra_lab_storage Kinetra::Runtime)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    # The explain cards (README, "On screen"): every scene shows nothing without a card. Needs
    # the presentation library, not a window.
    kinetra_add_doctest(kinetra_demo_explain_tests PREFIX kinetra_demo_explain
        SOURCES tests/explain_tests.cpp LIBRARIES kinetra_demo_presentation kinetra_demo_testing)
    # The scene file (demo/presentation/scene_file.h): every authored scene written, read back
    # and run as the code's world, the limits as problems, and the README's example file.
    kinetra_add_doctest(kinetra_demo_scene_file_tests PREFIX kinetra_demo_scene_file
        SOURCES tests/scene_file_tests.cpp LIBRARIES kinetra_demo_presentation kinetra_demo_testing)
    target_compile_definitions(kinetra_demo_scene_file_tests PRIVATE
        KINETRA_DEMO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    find_package(SDL2 REQUIRED)
    kinetra_add_doctest(kinetra_demo_presentation_tests PREFIX kinetra_demo_graphics
        SOURCES tests/presentation_tests.cpp LIBRARIES kinetra_demo_presentation SDL2::SDL2
        LABELS graphics)
endif()
# A build without the runtime (the `headless` preset) has Demo too, as i4sim and Evo: its runs
# without a window, `--inspect` and the agent channel (`--control-port`, kinetra_lab/control.h).
add_executable(kinetra_demo src/main.cpp)
target_link_libraries(kinetra_demo PRIVATE kinetra_demo_logic kinetra_lab_storage Kinetra::Control
    nlohmann_json::nlohmann_json)
kinetra_executable_icon(kinetra_demo)
if(KINETRA_BUILD_RUNTIME)
    target_compile_definitions(kinetra_demo PRIVATE DEMO_RUNTIME)
    target_link_libraries(kinetra_demo PRIVATE kinetra_demo_presentation)
endif()
if(BUILD_TESTING)
    add_test(NAME kinetra_demo_inspector_trace COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_demo>"
        "-DARGS=--seed;42;--ticks;3;--inspect;@SELECTOR@"
        "-DORACLE=$<TARGET_FILE:kinetra_demo_tests>"
        "-DORACLE_CASE=seeded resident Demo snapshots for the inspector trace"
        "-DEXPECT_SELECTOR=ON"
        "-DTICKS=3" "-DEXPECTED=CLI SELECTOR"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspector_trace.cmake")
    add_test(NAME kinetra_demo_inspector_trace_missing COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_demo>"
        "-DARGS=--seed;42;--ticks;3;--inspect;12345,67890"
        "-DTICKS=3" "-DEXPECTED=AGENT 12345,67890" "-DFIRST_EXPECTED=groups\":null"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspector_trace.cmake")
    # The run log of an `--inspect` run: a home without an agent is logged absent once, at the
    # first tick, not at each of the 50 (SMB-M87/Kinetra#402).
    add_test(NAME kinetra_demo_arguments:inspect-log COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_demo>" "-DLAB=demo" "-DSEED=42" "-DTICKS=50"
        "-DARGS=--inspect;12345,67890" "-DEXPECTED=agent absent@1"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/inspect-log"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspect_log.cmake")
    set_tests_properties(kinetra_demo_arguments:inspect-log PROPERTIES LABELS unit TIMEOUT 120)
    add_test(NAME kinetra_demo_inspector_trace_doorway COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_demo>"
        "-DARGS=--scenario;doorway;--seed;42;--ticks;3;--inspect;@SELECTOR@"
        "-DORACLE=$<TARGET_FILE:kinetra_demo_tests>"
        "-DORACLE_CASE=seeded Doorway snapshots for the inspector trace"
        "-DEXPECT_SELECTOR=ON"
        "-DTICKS=3" "-DEXPECTED=CLI SELECTOR"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspector_trace.cmake")
endif()
# Window-free: a number that is not one stops kinetra_demo with its own words.
kinetra_lab_add_argument_check(kinetra_demo_arguments:frames-text kinetra_demo
    "Demo: Invalid frame limit" --frames abc)
kinetra_lab_add_argument_check(kinetra_demo_arguments:frames-plus kinetra_demo
    "Demo: Invalid frame limit" --frames +5)
kinetra_lab_add_argument_check(kinetra_demo_arguments:frames-too-many kinetra_demo
    "Demo: Invalid frame limit" --frames 100001)
# The agent channel's flag (kinetra_lab/control.h): a port that is none, and a run it does not drive.
kinetra_lab_add_argument_check(kinetra_demo_arguments:control-port-text kinetra_demo
    "Demo: Invalid control port: abc" --control-port abc)
kinetra_lab_add_argument_check(kinetra_demo_arguments:control-port-ticks kinetra_demo
    "Demo: --control-port runs a --scenario without a window" --control-port 0 --ticks 3)
# The executable under the flag, driven over its socket (`step 1`, `quit`, exit 0).
kinetra_lab_add_control_session(kinetra_demo_control_session kinetra_demo --seed 7)
if(KINETRA_BUILD_RUNTIME)
    # A scene file that is broken or missing stops kinetra_demo with every problem, before a window.
    kinetra_lab_add_argument_check(kinetra_demo_arguments:scene-broken kinetra_demo
        "/data/radius: 0.05 is below 0.2" --scene "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/broken.json")
    kinetra_lab_add_argument_check(kinetra_demo_arguments:scene-broken-all kinetra_demo
        "/data/agents/1: \\[30,0\\] is outside" --scene "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/broken.json")
    kinetra_lab_add_argument_check(kinetra_demo_arguments:scene-missing kinetra_demo
        "Demo: Cannot read the scene file" --scene "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/none.json")
    # The same broken file in a folder named outside ASCII is read, not missing (#925).
    kinetra_lab_add_non_ascii_file(kinetra_demo_arguments:scene-non-ascii kinetra_demo --scene
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/broken.json" 2 "/data/radius: 0.05 is below 0.2")
    foreach(scene broken none)
        add_test(NAME kinetra_demo_arguments:scene-${scene}-exit COMMAND ${CMAKE_COMMAND}
            "-DPROGRAM=$<TARGET_FILE:kinetra_demo>" "-DSCENE=${CMAKE_CURRENT_SOURCE_DIR}/tests/data/${scene}.json"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/scene_exit.cmake")
        set_tests_properties(kinetra_demo_arguments:scene-${scene}-exit PROPERTIES LABELS unit TIMEOUT 30)
    endforeach()
    kinetra_lab_add_smoke(demo kinetra_demo)
    kinetra_lab_add_smoke(demo-scene kinetra_demo --scene "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/two-groups.json")
endif()
