add_library(kinetra_demo_logic
    src/application.cpp src/debug/choices.cpp src/debug/menu.cpp src/debug/trails.cpp src/frame/snapshots.cpp src/input/mapping.cpp src/input/picking.cpp src/scenario.cpp src/simulation.cpp src/snapshot.cpp
    src/world/agent.cpp src/world/body_store.cpp src/world/inspector.cpp src/world/passing_adapter.cpp src/world/player_walker.cpp src/world/population.cpp src/world/scenarios.cpp src/world/scene_layout.cpp src/world/selection.cpp src/world/showcase.cpp src/world/showcase_legs.cpp src/world/showcase_runner.cpp src/world/showcase_scripts.cpp
    src/world/terrain.cpp src/world/terrain_streamer.cpp src/world/tick.cpp src/world/flow_fields.cpp
    src/world/tuning.cpp)
target_include_directories(kinetra_demo_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_demo_logic PUBLIC Kinetra::Simulation kinetra_lab)
target_compile_features(kinetra_demo_logic PUBLIC cxx_std_20)
if(BUILD_TESTING)
    add_library(kinetra_demo_testing INTERFACE)
    target_include_directories(kinetra_demo_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_demo_testing INTERFACE kinetra_demo_logic kinetra_lab_testing)
    kinetra_add_doctest(kinetra_demo_crowd_tests PREFIX kinetra_demo_crowd
        SOURCES tests/crowd_stability_tests.cpp LIBRARIES kinetra_demo_testing
        LABELS soak TIMEOUT 900)
    kinetra_add_doctest(kinetra_demo_crowd_characterization_tests PREFIX kinetra_demo_crowd_characterization
        SOURCES tests/crowd_characterization_tests.cpp LIBRARIES kinetra_demo_testing LABELS long)
    kinetra_add_doctest(kinetra_demo_characterization_tests PREFIX kinetra_demo_characterization
        SOURCES tests/scene_characterization_tests.cpp LIBRARIES kinetra_demo_testing)
    kinetra_lab_label_long(kinetra_demo_characterization_tests kinetra_demo_characterization --test-suite=long)
    kinetra_add_doctest(kinetra_demo_passing_tests PREFIX kinetra_demo_passing
        SOURCES tests/passing_tests.cpp LIBRARIES kinetra_demo_testing)
    kinetra_add_doctest(kinetra_demo_metamorphic_tests PREFIX kinetra_demo_metamorphic
        SOURCES tests/metamorphic_tests.cpp LIBRARIES kinetra_demo_testing)
    kinetra_lab_label_long(kinetra_demo_metamorphic_tests kinetra_demo_metamorphic --test-suite=long)
    kinetra_add_doctest(kinetra_demo_snapshot_tests PREFIX kinetra_demo_snapshot
        SOURCES tests/snapshot_tests.cpp LIBRARIES kinetra_demo_testing LABELS long)
    kinetra_add_doctest(kinetra_demo_terrain_tests PREFIX kinetra_demo_terrain
        SOURCES tests/terrain_tests.cpp LIBRARIES kinetra_demo_logic)
    kinetra_lab_label_long(kinetra_demo_terrain_tests kinetra_demo_terrain --test-suite=long)
    kinetra_add_doctest(kinetra_demo_tests PREFIX kinetra_demo
        SOURCES tests/application_tests.cpp tests/debug_menu_tests.cpp tests/picking_tests.cpp tests/scenario_tests.cpp
            tests/showcase_tests.cpp tests/world_classes_tests.cpp
        LIBRARIES kinetra_demo_testing kinetra_lab nlohmann_json::nlohmann_json)
    kinetra_lab_label_long(kinetra_demo_tests kinetra_demo --test-suite=long)
    kinetra_add_doctest(kinetra_demo_control_tests PREFIX kinetra_demo_control
        SOURCES tests/control_tests.cpp LIBRARIES kinetra_demo_logic Kinetra::Control)
    add_library(kinetra_demo_bench_adapter STATIC tests/bench_adapter.cpp)
    target_link_libraries(kinetra_demo_bench_adapter
        PUBLIC kinetra_demo_testing Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_demo_bench_adapter_tests PREFIX kinetra_demo_bench_adapter
        SOURCES tests/bench_adapter_tests.cpp LIBRARIES kinetra_demo_bench_adapter nlohmann_json::nlohmann_json)
    kinetra_lab_label_long(kinetra_demo_bench_adapter_tests kinetra_demo_bench_adapter --test-suite=long)
    target_compile_definitions(kinetra_demo_bench_adapter_tests PRIVATE
        KINETRA_DEMO_EXPERIMENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/experiments")
    add_test(NAME kinetra_demo_bench_smoke COMMAND ${CMAKE_COMMAND}
        "-DBENCH=$<TARGET_FILE:kinetra_bench>"
        "-DEXPERIMENT=${CMAKE_CURRENT_SOURCE_DIR}/experiments/smoke.json"
        "-DCOMPARISON=${CMAKE_CURRENT_SOURCE_DIR}/experiments/comparison-smoke.json"
        "-DCONVERGENCE=${CMAKE_CURRENT_SOURCE_DIR}/experiments/convergence-smoke.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/bench-smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bench_smoke.cmake")
    set_tests_properties(kinetra_demo_bench_smoke PROPERTIES LABELS "unit;long")
endif()
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_demo_presentation src/presentation/effects.cpp src/presentation/renderer.cpp
        src/presentation/scene_file.cpp src/presentation/session.cpp)
    target_link_libraries(kinetra_demo_presentation
        PUBLIC kinetra_demo_logic kinetra_lab kinetra_lab_storage Kinetra::Runtime)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_demo_explain_tests PREFIX kinetra_demo_explain
        SOURCES tests/explain_tests.cpp LIBRARIES kinetra_demo_presentation kinetra_demo_testing)
    kinetra_lab_label_long(kinetra_demo_explain_tests kinetra_demo_explain --test-suite=long)
    kinetra_add_doctest(kinetra_demo_effects_tests PREFIX kinetra_demo_effects
        SOURCES tests/effects_tests.cpp LIBRARIES kinetra_demo_presentation kinetra_demo_testing)
    kinetra_add_doctest(kinetra_demo_scene_file_tests PREFIX kinetra_demo_scene_file
        SOURCES tests/scene_file_tests.cpp LIBRARIES kinetra_demo_presentation kinetra_demo_testing)
    target_compile_definitions(kinetra_demo_scene_file_tests PRIVATE
        KINETRA_DEMO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    find_package(SDL2 REQUIRED)
    kinetra_add_doctest(kinetra_demo_presentation_tests PREFIX kinetra_demo_graphics
        SOURCES tests/presentation_tests.cpp tests/scene_view_tests.cpp
        LIBRARIES kinetra_demo_presentation kinetra_demo_testing SDL2::SDL2
        LABELS graphics)
endif()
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
kinetra_lab_add_argument_check(kinetra_demo_arguments:usage-names-scenarios kinetra_demo
    "--scenario terrain[|]gravity[|].*[|]swarm[|]rally [|] --scene FILE[]]" --unknown x)
kinetra_lab_add_argument_check(kinetra_demo_arguments:frames-text kinetra_demo
    "Demo: Invalid frame limit" --frames abc)
kinetra_lab_add_argument_check(kinetra_demo_arguments:frames-plus kinetra_demo
    "Demo: Invalid frame limit" --frames +5)
kinetra_lab_add_argument_check(kinetra_demo_arguments:frames-too-many kinetra_demo
    "Demo: Invalid frame limit" --frames 100001)
kinetra_lab_add_argument_check(kinetra_demo_arguments:control-port-text kinetra_demo
    "Demo: Invalid control port: abc" --control-port abc)
kinetra_lab_add_argument_check(kinetra_demo_arguments:control-port-ticks kinetra_demo
    "Demo: --control-port runs a --scenario without a window" --control-port 0 --ticks 3)
kinetra_lab_add_control_session(kinetra_demo_control_session kinetra_demo --seed 7)
kinetra_lab_add_record_session(kinetra_demo_control_record_session kinetra_demo --seed 7)
kinetra_lab_add_record_session(kinetra_demo_control_record_session:slow kinetra_demo --seed 7
    SESSION "set demo.simulation.ups 30|step 5|run-to 30|pause|step 10|run-to 60" PART 40 WHOLE 60)
kinetra_lab_add_replay(kinetra_demo_control_replay:terrain-7 kinetra_demo labs/demo/tests/records/terrain-7.run 250)
kinetra_lab_add_argument_check(kinetra_demo_arguments:to-without-replay kinetra_demo
    "Demo: --to TICK is for --replay FILE" --to 5)
kinetra_lab_add_argument_check(kinetra_demo_arguments:replay-control-port kinetra_demo
    "Demo: --replay runs without --control-port" --replay x.run --control-port 0)
kinetra_lab_add_argument_check(kinetra_demo_arguments:record-without-run kinetra_demo
    "Demo: --record FILE records a --control-port run or a --replay FILE" --record x.run)
kinetra_lab_add_argument_check(kinetra_demo_arguments:replay-missing kinetra_demo
    "Demo: Cannot read the run record" --replay missing.run)
kinetra_lab_add_argument_check(kinetra_demo_arguments:replay-seed kinetra_demo
    "Demo: --replay FILE takes its seed and scenario from the record"
    --replay ${CMAKE_CURRENT_SOURCE_DIR}/tests/records/terrain-7.run --seed 3)
if(KINETRA_BUILD_RUNTIME)
    kinetra_lab_add_argument_check(kinetra_demo_arguments:scene-broken kinetra_demo
        "/data/radius: 0.05 is below 0.2" --scene "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/broken.json")
    kinetra_lab_add_argument_check(kinetra_demo_arguments:scene-broken-all kinetra_demo
        "/data/agents/1: \\[30,0\\] is outside" --scene "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/broken.json")
    kinetra_lab_add_argument_check(kinetra_demo_arguments:scene-missing kinetra_demo
        "Demo: Cannot read the scene file" --scene "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/none.json")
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

if(KINETRA_BUILD_RUNTIME)
    add_executable(kinetra_demo_sketches sketches/main.cpp ${CMAKE_SOURCE_DIR}/tools/capture/src/png.cpp)
    target_include_directories(kinetra_demo_sketches PRIVATE ${CMAKE_SOURCE_DIR}/tools/capture/include)
    find_package(ZLIB REQUIRED)
    target_link_libraries(kinetra_demo_sketches PRIVATE kinetra_demo_presentation ZLIB::ZLIB)
endif()
