add_library(kinetra_i4sim_logic src/controller.cpp src/control/blueprint_session.cpp src/control/compare.cpp src/control/controller_menu.cpp
    src/control/floor_draft.cpp src/control/picking.cpp src/control/piece_note.cpp src/control/view_control.cpp
    src/blueprint/blueprint.cpp src/blueprint/blueprint_format.cpp src/blueprint/floor_edit.cpp
    src/blueprint/floor_problems.cpp src/blueprint/scenario.cpp
    src/simulation/contact_resolver.cpp src/simulation/floor_plan.cpp
    src/simulation/deletion_forecast.cpp src/simulation/floor_change.cpp src/simulation/flow_metrics.cpp src/simulation/geometry.cpp src/simulation/goals.cpp
    src/simulation/inspector.cpp src/simulation/make_way.cpp src/simulation/model.cpp
    src/simulation/motion_step.cpp
    src/simulation/mover_motion.cpp src/simulation/mover_steering.cpp
    src/simulation/neighbor_query.cpp src/simulation/parking.cpp src/simulation/planning.cpp src/simulation/predictive_passing.cpp
    src/simulation/production.cpp src/simulation/reach.cpp src/simulation/right_of_way_adapter.cpp src/simulation/routing.cpp
    src/simulation/safety_stop.cpp src/simulation/shuttle.cpp src/simulation/simulation.cpp src/simulation/snapshot.cpp src/simulation/state.cpp
    src/simulation/disruptions.cpp src/simulation/run_report.cpp src/simulation/stall_detector.cpp src/simulation/per_tick_settings.cpp src/simulation/traffic.cpp
    src/simulation/planning_metrics.cpp src/simulation/wait_graph.cpp)
target_include_directories(kinetra_i4sim_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_i4sim_logic PUBLIC Kinetra::Simulation kinetra_lab
    PRIVATE nlohmann_json::nlohmann_json)
target_compile_features(kinetra_i4sim_logic PUBLIC cxx_std_20)
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    message(FATAL_ERROR "The i4sim blueprint copy needs CMAKE_RUNTIME_OUTPUT_DIRECTORY, "
        "which the root CMakeLists.txt sets for all executables")
endif()
get_property(kinetra_i4sim_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
set(kinetra_i4sim_blueprint_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
if(kinetra_i4sim_multi_config)
    string(APPEND kinetra_i4sim_blueprint_directory "/$<CONFIG>")
endif()
add_custom_target(kinetra_i4sim_blueprints ALL
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${kinetra_i4sim_blueprint_directory}/i4sim-blueprints"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/blueprints"
        "${kinetra_i4sim_blueprint_directory}/i4sim-blueprints"
    COMMENT "Copying i4sim blueprints"
    VERBATIM)
set(KINETRA_I4SIM_BLUEPRINT_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/blueprints" CACHE INTERNAL
    "The i4sim blueprint catalog in the source tree")
function(kinetra_i4sim_bundle_blueprints target)
    get_target_property(output_directory ${target} RUNTIME_OUTPUT_DIRECTORY)
    if(NOT output_directory STREQUAL CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        message(FATAL_ERROR "${target} writes to '${output_directory}', but the i4sim blueprints "
            "are copied to CMAKE_RUNTIME_OUTPUT_DIRECTORY '${CMAKE_RUNTIME_OUTPUT_DIRECTORY}'")
    endif()
    add_dependencies(${target} kinetra_i4sim_blueprints)
    if(EMSCRIPTEN)
        target_link_options(${target} PRIVATE
            "--embed-file=${KINETRA_I4SIM_BLUEPRINT_SOURCE}@/i4sim-blueprints")
        file(GLOB_RECURSE blueprint_files CONFIGURE_DEPENDS "${KINETRA_I4SIM_BLUEPRINT_SOURCE}/*")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${blueprint_files})
    endif()
endfunction()
add_executable(kinetra_i4sim src/main.cpp)
target_link_libraries(kinetra_i4sim PRIVATE kinetra_i4sim_logic kinetra_lab_storage Kinetra::Control
    nlohmann_json::nlohmann_json)
kinetra_i4sim_bundle_blueprints(kinetra_i4sim)
kinetra_executable_icon(kinetra_i4sim)
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_i4sim_presentation src/presentation/blueprint_screen.cpp src/presentation/compare_view.cpp src/presentation/disruption_view.cpp src/presentation/end_report.cpp src/presentation/feedback.cpp
        src/presentation/floor_desk.cpp src/presentation/floor_editor.cpp src/presentation/floor_editor_view.cpp
        src/presentation/floor_files.cpp src/presentation/floor_panel.cpp src/presentation/hud.cpp
        src/presentation/session.cpp src/presentation/start_cards.cpp src/presentation/world_view.cpp)
    target_link_libraries(kinetra_i4sim_presentation
        PUBLIC kinetra_i4sim_logic kinetra_lab kinetra_lab_storage Kinetra::Launcher)
    target_compile_definitions(kinetra_i4sim PRIVATE I4SIM_RUNTIME)
    target_link_libraries(kinetra_i4sim PRIVATE kinetra_i4sim_presentation)
    kinetra_lab_add_smoke(i4sim kinetra_i4sim)
    kinetra_lab_add_smoke(i4sim-run kinetra_i4sim
        --blueprint ${CMAKE_CURRENT_SOURCE_DIR}/blueprints/3840x2400.json --run --ups 200)
    if(TEST kinetra_smoke:i4sim-run)
        set_tests_properties(kinetra_smoke:i4sim-run PROPERTIES FAIL_REGULAR_EXPRESSION "i4sim: ")
    endif()
endif()
kinetra_lab_add_non_ascii_file(kinetra_i4sim_arguments:blueprint-non-ascii kinetra_i4sim --blueprint
    ${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json 0 "i4sim: 3 ticks" --ticks 3)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:frames-text kinetra_i4sim
    "i4sim: Invalid numeric argument" --frames abc)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:seed-trailing kinetra_i4sim
    "i4sim: Invalid numeric argument" --seed 42x)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:seed-negative kinetra_i4sim
    "i4sim: Invalid numeric argument" --seed -1)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:ticks-too-many kinetra_i4sim
    "i4sim: Argument outside supported range" --ticks 100000001)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:control-port-text kinetra_i4sim
    "i4sim: Invalid control port: x" --control-port x)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:control-port-blueprint kinetra_i4sim
    "i4sim: --control-port runs a --blueprint FILE without a window" --control-port 0)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:control-port-frames kinetra_i4sim
    "i4sim: --control-port runs a --blueprint FILE without a window" --control-port 0
    --blueprint ${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json --frames 3)
kinetra_lab_add_control_session(kinetra_i4sim_control_session kinetra_i4sim
    --blueprint ${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json)
kinetra_lab_add_record_session(kinetra_i4sim_control_record_session kinetra_i4sim
    --blueprint labs/i4sim/blueprints/showcase/corridor-passing.json)
kinetra_lab_add_record_session(kinetra_i4sim_control_record_session:slow-restart kinetra_i4sim
    --blueprint labs/i4sim/blueprints/1680x960+.json
    SESSION "input tap q|step 5|run-to 30|pause|input tap r|step 10|run-to 20" PART 40 WHOLE 50)
kinetra_lab_add_replay(kinetra_i4sim_control_replay:1680x960-5 kinetra_i4sim labs/i4sim/tests/records/1680x960-5.run 200)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:replay-missing kinetra_i4sim
    "Cannot read the run record" --replay missing.run)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:replay-blueprint kinetra_i4sim
    "--replay FILE takes its blueprint, seed and ups from the record"
    --replay ${CMAKE_CURRENT_SOURCE_DIR}/tests/records/1680x960-5.run --ups 100)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:replay-elsewhere kinetra_i4sim
    "a relative blueprint is read from the directory the run was recorded in"
    --replay ${CMAKE_CURRENT_SOURCE_DIR}/tests/records/1680x960-5.run)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:log-level-unknown kinetra_i4sim
    "i4sim: --log-level takes off, error, warn, info, debug or trace, not 'loud'" --log-level loud)
if(BUILD_TESTING)
    add_test(NAME kinetra_i4sim_arguments:run-log COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_i4sim>"
        "-DBLUEPRINT=${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-recovery.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/run-log"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_log.cmake")
    set_tests_properties(kinetra_i4sim_arguments:run-log PROPERTIES LABELS unit TIMEOUT 120)
    add_test(NAME kinetra_i4sim_arguments:output COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_i4sim>"
        "-DBLUEPRINT=${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-recovery.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/output"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/output.cmake")
    set_tests_properties(kinetra_i4sim_arguments:output PROPERTIES LABELS unit TIMEOUT 120)
endif()
if(KINETRA_LAB_FUZZ_TARGETS)
    add_executable(kinetra_i4sim_blueprint_fuzz tests/blueprint_fuzz.cpp)
    target_link_libraries(kinetra_i4sim_blueprint_fuzz PRIVATE kinetra_i4sim_logic)
    target_link_options(kinetra_i4sim_blueprint_fuzz PRIVATE -fsanitize=fuzzer)
    if(BUILD_TESTING)
        set(fuzz_directory "${CMAKE_CURRENT_BINARY_DIR}/blueprint-fuzz")
        file(MAKE_DIRECTORY "${fuzz_directory}/corpus")
        add_test(NAME kinetra_i4sim_blueprint_fuzz:smoke COMMAND kinetra_i4sim_blueprint_fuzz
            -seed=1 -max_total_time=20 -timeout=10 -rss_limit_mb=2048 -print_final_stats=1
            "-dict=${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/blueprint.dict"
            "-artifact_prefix=${fuzz_directory}/"
            "${fuzz_directory}/corpus" "${CMAKE_CURRENT_SOURCE_DIR}/blueprints"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/seeds")
        set_tests_properties(kinetra_i4sim_blueprint_fuzz:smoke PROPERTIES LABELS fuzz TIMEOUT 120)
    endif()
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_i4sim_explain_tests PREFIX kinetra_i4sim_explain
        SOURCES tests/explain_tests.cpp tests/floor_editor_tests.cpp tests/floor_files_tests.cpp tests/floor_running_tests.cpp tests/floor_share_tests.cpp tests/floor_start_tests.cpp
        LIBRARIES kinetra_i4sim_presentation kinetra_i4sim_testing)
    kinetra_lab_label_long(kinetra_i4sim_explain_tests kinetra_i4sim_explain --test-suite=long)
    kinetra_add_doctest(kinetra_i4sim_feedback_tests PREFIX kinetra_i4sim_feedback
        SOURCES tests/feedback_tests.cpp LIBRARIES kinetra_i4sim_presentation kinetra_i4sim_testing)
    kinetra_add_doctest(kinetra_i4sim_reservation_view_tests PREFIX kinetra_i4sim_reservation_view
        SOURCES tests/reservation_view_tests.cpp LIBRARIES kinetra_i4sim_presentation kinetra_i4sim_testing)
endif()
if(BUILD_TESTING)
    add_test(NAME kinetra_i4sim_inspector_trace COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_i4sim>"
        "-DARGS=--blueprint;${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json;--ticks;3;--inspect;0"
        "-DEQUIVALENT_ARGS=--blueprint;${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json;--ticks;3;--inspect;APM4220_west"
        "-DNORMAL_ARGS=--blueprint;${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json;--ticks;3"
        "-DORACLE=$<TARGET_FILE:kinetra_i4sim_tests>" "-DORACLE_CASE=corridor snapshots for the inspector trace"
        "-DTICKS=3" "-DEXPECTED=CURRENT WAIT"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/../shared/tests/inspector_trace.cmake")
    add_library(kinetra_i4sim_testing INTERFACE)
    target_include_directories(kinetra_i4sim_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_i4sim_testing INTERFACE kinetra_i4sim_logic kinetra_lab_testing)
    target_compile_definitions(kinetra_i4sim_testing
        INTERFACE KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/blueprints"
                  KINETRA_I4SIM_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
    add_executable(kinetra_i4sim_motion_benchmark tests/motion_benchmark.cpp tests/motion_run.cpp tests/invariants.cpp)
    target_link_libraries(kinetra_i4sim_motion_benchmark PRIVATE kinetra_i4sim_testing)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_motion_benchmark)
    add_test(NAME kinetra_i4sim_benchmark_duplicate_blueprint_stems COMMAND ${CMAKE_COMMAND}
        "-DBENCHMARK=$<TARGET_FILE:kinetra_i4sim_motion_benchmark>"
        "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/test-environment.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/benchmark-same-stem"
        -DFIRST_STEM=floor -DSECOND_STEM=floor
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/benchmark_log_names.cmake")
    add_test(NAME kinetra_i4sim_benchmark_duplicate_seeds COMMAND kinetra_i4sim_motion_benchmark
        --seed 42 --seed 42 --ticks 1 --events "${CMAKE_CURRENT_BINARY_DIR}/benchmark-events")
    set_tests_properties(kinetra_i4sim_benchmark_duplicate_seeds PROPERTIES
        PASS_REGULAR_EXPRESSION "Duplicate seed for event logs")
    if(UNIX)
        add_test(NAME kinetra_i4sim_benchmark_unicode_log_names COMMAND ${CMAKE_COMMAND}
            "-DBENCHMARK=$<TARGET_FILE:kinetra_i4sim_motion_benchmark>"
            "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/test-environment.json"
            "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/benchmark-unicode"
            -DFIRST_STEM=Étage -DSECOND_STEM=étage
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/benchmark_log_names.cmake")
    endif()
    add_library(kinetra_i4sim_bench_adapter STATIC tests/bench_adapter.cpp tests/motion_run.cpp tests/invariants.cpp
        tests/transform.cpp)
    target_link_libraries(kinetra_i4sim_bench_adapter PUBLIC kinetra_i4sim_testing Kinetra::Experiment
        PRIVATE nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_i4sim_bench_adapter_tests PREFIX kinetra_i4sim_bench_adapter
        SOURCES tests/bench_adapter_tests.cpp LIBRARIES kinetra_i4sim_bench_adapter Kinetra::TestArtifacts)
    kinetra_lab_label_long(kinetra_i4sim_bench_adapter_tests kinetra_i4sim_bench_adapter --test-suite=long)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_bench_adapter_tests)
    kinetra_add_doctest(kinetra_i4sim_tests PREFIX kinetra_i4sim
        SOURCES tests/simulation_tests.cpp tests/snapshot_tests.cpp tests/disruption_tests.cpp
            tests/planning_tests.cpp tests/assignment_tests.cpp tests/plan_only_tests.cpp
            tests/reservation_tests.cpp tests/hand_goal_tests.cpp tests/parking_tests.cpp
            tests/parking_by_demand_tests.cpp tests/waiting_mover_tests.cpp
        LIBRARIES kinetra_i4sim_floor_changes nlohmann_json::nlohmann_json)
    kinetra_lab_label_long(kinetra_i4sim_tests kinetra_i4sim --test-suite=long)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_tests)
    kinetra_add_doctest(kinetra_i4sim_hand_goal_measure_tests PREFIX kinetra_i4sim_hand_goal_measure
        SOURCES tests/hand_goal_measure_tests.cpp LIBRARIES kinetra_i4sim_testing LABELS slow TIMEOUT 1800)
    kinetra_lab_start_first(
        "kinetra_i4sim_hand_goal_measure:goals by hand, 40 seeds: at most 15 in 100 runs stand over 60 s, 3 in 100 more products")
    kinetra_add_doctest(kinetra_i4sim_floor_tests PREFIX kinetra_i4sim_floor
        SOURCES tests/floor_draft_tests.cpp tests/floor_edit_tests.cpp tests/floor_format_tests.cpp tests/floor_problems_tests.cpp
                tests/floor_rules_tests.cpp
        LIBRARIES kinetra_i4sim_testing)
    add_library(kinetra_i4sim_floor_changes STATIC tests/floor_changes.cpp tests/invariants.cpp)
    target_link_libraries(kinetra_i4sim_floor_changes PUBLIC kinetra_i4sim_testing)
    kinetra_add_doctest(kinetra_i4sim_floor_change_tests PREFIX kinetra_i4sim_floor_change
        SOURCES tests/floor_change_tests.cpp tests/floor_change_contract_tests.cpp
                tests/floor_change_orders_tests.cpp tests/floor_change_rooms_tests.cpp
                tests/floor_paused_tests.cpp tests/reach_tests.cpp tests/reach_contract_tests.cpp
                tests/floor_paused_contract_tests.cpp tests/piece_note_tests.cpp
                tests/piece_note_contract_tests.cpp
        LIBRARIES kinetra_i4sim_floor_changes)
    kinetra_lab_label_long(kinetra_i4sim_floor_change_tests kinetra_i4sim_floor_change --test-suite=long)
    kinetra_add_doctest(kinetra_i4sim_floor_change_soak PREFIX kinetra_i4sim_floor_change_soak
        SOURCES tests/floor_change_soak.cpp LIBRARIES kinetra_i4sim_floor_changes LABELS soak TIMEOUT 900)
    kinetra_add_doctest(kinetra_i4sim_golden_tests PREFIX kinetra_i4sim_golden
        SOURCES tests/golden_tests.cpp LIBRARIES kinetra_i4sim_testing)
    kinetra_lab_label_long(kinetra_i4sim_golden_tests kinetra_i4sim_golden --test-suite=long)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_golden_tests)
    kinetra_add_doctest(kinetra_i4sim_contact_tests PREFIX kinetra_i4sim_contact
        SOURCES tests/contact_tests.cpp LIBRARIES kinetra_i4sim_testing LABELS soak TIMEOUT 900)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_contact_tests)
    kinetra_add_doctest(kinetra_i4sim_pressure_tests PREFIX kinetra_i4sim_pressure
        SOURCES tests/pressure_tests.cpp LIBRARIES kinetra_i4sim_testing LABELS long)
    kinetra_add_doctest(kinetra_i4sim_metamorphic_tests PREFIX kinetra_i4sim_metamorphic
        SOURCES tests/metamorphic_tests.cpp LIBRARIES kinetra_i4sim_bench_adapter LABELS long)
    kinetra_add_doctest(kinetra_i4sim_controller_tests PREFIX kinetra_i4sim_controller
        SOURCES tests/controller_tests.cpp tests/compare_tests.cpp tests/picking_tests.cpp
                tests/shipped_settings_tests.cpp tests/default_motion_tests.cpp
        LIBRARIES kinetra_i4sim_testing)
    kinetra_lab_label_long(kinetra_i4sim_controller_tests kinetra_i4sim_controller --test-suite=long)
    kinetra_add_doctest(kinetra_i4sim_control_tests PREFIX kinetra_i4sim_control
        SOURCES tests/control_tests.cpp LIBRARIES kinetra_i4sim_testing Kinetra::Control)
    add_test(NAME kinetra_i4sim_relocation COMMAND ${CMAKE_COMMAND}
        "-DPROBE=$<TARGET_FILE:kinetra_i4sim_tests>"
        "-DRESOURCES=${CMAKE_CURRENT_SOURCE_DIR}/blueprints"
        "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/relocation-test"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/relocation_tests.cmake")
    if(KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
        find_package(SDL2 REQUIRED)
        find_package(OpenGL REQUIRED)
        kinetra_add_doctest(kinetra_i4sim_presentation_tests PREFIX kinetra_i4sim_graphics
            SOURCES tests/presentation_tests.cpp tests/compare_view_tests.cpp tests/floor_editor_view_tests.cpp tests/floor_picture_tests.cpp
                    tests/scene_view_tests.cpp
            LIBRARIES kinetra_i4sim_presentation kinetra_i4sim_testing SDL2::SDL2 OpenGL::GL
            LABELS graphics)
        kinetra_i4sim_bundle_blueprints(kinetra_i4sim_presentation_tests)
    endif()
endif()
