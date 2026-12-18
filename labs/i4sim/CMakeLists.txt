# Headless: the simulation, its loaders and the session's controller.
add_library(kinetra_i4sim_logic src/controller.cpp src/control/blueprint_session.cpp src/control/controller_menu.cpp src/control/view_control.cpp
    src/blueprint/blueprint.cpp src/blueprint/scenario.cpp
    src/simulation/contact_resolver.cpp src/simulation/floor_plan.cpp
    src/simulation/flow_metrics.cpp src/simulation/geometry.cpp src/simulation/goals.cpp
    src/simulation/inspector.cpp src/simulation/make_way.cpp src/simulation/model.cpp
    src/simulation/motion_step.cpp
    src/simulation/mover_motion.cpp src/simulation/mover_steering.cpp
    src/simulation/neighbor_query.cpp src/simulation/predictive_passing.cpp
    src/simulation/production.cpp src/simulation/right_of_way_adapter.cpp src/simulation/routing.cpp
    src/simulation/safety_stop.cpp src/simulation/shuttle.cpp src/simulation/simulation.cpp src/simulation/snapshot.cpp src/simulation/state.cpp
    src/simulation/stall_detector.cpp src/simulation/per_tick_settings.cpp src/simulation/traffic.cpp)
target_include_directories(kinetra_i4sim_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# kinetra_lab: the controller uses the headless input policy in kinetra_lab/input.h.
target_link_libraries(kinetra_i4sim_logic PUBLIC Kinetra::Simulation kinetra_lab
    PRIVATE nlohmann_json::nlohmann_json)
target_compile_features(kinetra_i4sim_logic PUBLIC cxx_std_20)
# Keep resources beside every executable that can open the factory. Resolve their
# location at runtime so moving a complete bundle does not retain a build-machine path.
# All executables share CMAKE_RUNTIME_OUTPUT_DIRECTORY, so one target copies the catalog
# once per build. A copy per executable raced: concurrent `cmake -E copy_directory` runs
# into one directory fail with "No such file or directory" when executables link in parallel.
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    message(FATAL_ERROR "The i4sim blueprint copy needs CMAKE_RUNTIME_OUTPUT_DIRECTORY, "
        "which the root CMakeLists.txt sets for all executables")
endif()
get_property(kinetra_i4sim_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
set(kinetra_i4sim_blueprint_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
if(kinetra_i4sim_multi_config)
    # Multi-config generators append the configuration to the output directory.
    string(APPEND kinetra_i4sim_blueprint_directory "/$<CONFIG>")
endif()
# Always out of date, so every build refreshes the catalog: edited, added or renamed
# blueprints arrive without a file list or a relink (the former copy ran only after a
# relink). Dependents wait for it but do not relink because of it. The old copy is removed
# first, so a deleted or renamed blueprint does not linger in an existing build directory.
add_custom_target(kinetra_i4sim_blueprints ALL
    # remove_directory rather than rm: `cmake -E rm` needs CMake 3.17, the minimum is 3.16.
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${kinetra_i4sim_blueprint_directory}/i4sim-blueprints"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/blueprints"
        "${kinetra_i4sim_blueprint_directory}/i4sim-blueprints"
    COMMENT "Copying i4sim blueprints"
    VERBATIM)
# Cached, so kinetra_i4sim_bundle_blueprints() finds the catalog when launcher/ calls it.
set(KINETRA_I4SIM_BLUEPRINT_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/blueprints" CACHE INTERNAL
    "The i4sim blueprint catalog in the source tree")
# Makes `target` build after the blueprint copy. Fails at configure time when the target
# writes its executable outside the shared output directory, where it would miss the catalog.
function(kinetra_i4sim_bundle_blueprints target)
    get_target_property(output_directory ${target} RUNTIME_OUTPUT_DIRECTORY)
    if(NOT output_directory STREQUAL CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        message(FATAL_ERROR "${target} writes to '${output_directory}', but the i4sim blueprints "
            "are copied to CMAKE_RUNTIME_OUTPUT_DIRECTORY '${CMAKE_RUNTIME_OUTPUT_DIRECTORY}'")
    endif()
    add_dependencies(${target} kinetra_i4sim_blueprints)
    if(EMSCRIPTEN)
        # A web page reads no directory beside it: the catalog goes into the page's own
        # in-memory file system, where default_blueprint_directory() looks on the web.
        target_link_options(${target} PRIVATE
            "--embed-file=${KINETRA_I4SIM_BLUEPRINT_SOURCE}@/i4sim-blueprints")
        # Relinks when a blueprint changes, is added or is removed.
        file(GLOB_RECURSE blueprint_files CONFIGURE_DEPENDS "${KINETRA_I4SIM_BLUEPRINT_SOURCE}/*")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${blueprint_files})
    endif()
endfunction()
add_executable(kinetra_i4sim src/main.cpp)
# kinetra_lab_storage: the command line and its paths in UTF-8 (#925), in a headless build too.
# Kinetra::Control: the agent channel's socket (`--control-port`, i4sim/control.h).
target_link_libraries(kinetra_i4sim PRIVATE kinetra_i4sim_logic kinetra_lab_storage Kinetra::Control
    nlohmann_json::nlohmann_json)
kinetra_i4sim_bundle_blueprints(kinetra_i4sim)
kinetra_executable_icon(kinetra_i4sim)
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_i4sim_presentation src/presentation/blueprint_screen.cpp src/presentation/hud.cpp
        src/presentation/session.cpp src/presentation/world_view.cpp)
    # Launcher: the blueprint screen reuses LaunchMenu's pagination. kinetra_lab_storage: the
    # run's store in the guide's memory (kinetra_lab/guide.h).
    target_link_libraries(kinetra_i4sim_presentation
        PUBLIC kinetra_i4sim_logic kinetra_lab kinetra_lab_storage Kinetra::Launcher)
    target_compile_definitions(kinetra_i4sim PRIVATE I4SIM_RUNTIME)
    target_link_libraries(kinetra_i4sim PRIVATE kinetra_i4sim_presentation)
    # The blueprint screen, and a loaded factory that runs and draws its movers.
    kinetra_lab_add_smoke(i4sim kinetra_i4sim)
    kinetra_lab_add_smoke(i4sim-run kinetra_i4sim
        --blueprint ${CMAKE_CURRENT_SOURCE_DIR}/blueprints/3840x2400.json --run --ups 200)
    # A blueprint that fails to load leaves the session on the blueprint screen and still
    # exits with 0; report_error's "i4sim: " line on stderr is the sign of it.
    if(TEST kinetra_smoke:i4sim-run)
        set_tests_properties(kinetra_smoke:i4sim-run PROPERTIES FAIL_REGULAR_EXPRESSION "i4sim: ")
    endif()
endif()
# Window-free, and in the headless build too: a text that is no number, and a number above
# what its option takes, each stop kinetra_i4sim with their own words.
# A blueprint in a folder named outside ASCII is read and runs without a window (#925).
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
# The agent channel's flag (kinetra_lab/control.h): a port that is none, and one without a blueprint.
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:control-port-text kinetra_i4sim
    "i4sim: Invalid control port: x" --control-port x)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:control-port-blueprint kinetra_i4sim
    "i4sim: --control-port runs a --blueprint FILE without a window" --control-port 0)
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:control-port-frames kinetra_i4sim
    "i4sim: --control-port runs a --blueprint FILE without a window" --control-port 0
    --blueprint ${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json --frames 3)
# The executable under the flag, driven over its socket (`step 1`, `quit`, exit 0).
kinetra_lab_add_control_session(kinetra_i4sim_control_session kinetra_i4sim
    --blueprint ${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-passing.json)
# A `--ticks` run's log file, and a `--log-level` that stops the program before it runs (#402).
kinetra_lab_add_argument_check(kinetra_i4sim_arguments:log-level-unknown kinetra_i4sim
    "i4sim: --log-level takes off, error, warn, info, debug or trace, not 'loud'" --log-level loud)
if(BUILD_TESTING)
    add_test(NAME kinetra_i4sim_arguments:run-log COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:kinetra_i4sim>"
        "-DBLUEPRINT=${CMAKE_CURRENT_SOURCE_DIR}/blueprints/showcase/corridor-recovery.json"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/run-log"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_log.cmake")
    set_tests_properties(kinetra_i4sim_arguments:run-log PROPERTIES LABELS unit TIMEOUT 120)
endif()
# libFuzzer target of the blueprint loaders, only with KINETRA_LAB_FUZZ and Clang (the fuzz
# preset); seeded with the catalog, with tests/fuzz/blueprint.dict; longer runs in tests/README.md.
if(KINETRA_LAB_FUZZ_TARGETS)
    add_executable(kinetra_i4sim_blueprint_fuzz tests/blueprint_fuzz.cpp)
    target_link_libraries(kinetra_i4sim_blueprint_fuzz PRIVATE kinetra_i4sim_logic)
    target_link_options(kinetra_i4sim_blueprint_fuzz PRIVATE -fsanitize=fuzzer)
    if(BUILD_TESTING)
        # A fixed-time, fixed-seed run: passes when no input crashed, hung or threw anything but
        # std::runtime_error. New inputs go to the first, scratch corpus, never to the sources.
        set(fuzz_directory "${CMAKE_CURRENT_BINARY_DIR}/blueprint-fuzz")
        file(MAKE_DIRECTORY "${fuzz_directory}/corpus")
        add_test(NAME kinetra_i4sim_blueprint_fuzz:smoke COMMAND kinetra_i4sim_blueprint_fuzz
            -seed=1 -max_total_time=20 -timeout=10 -rss_limit_mb=2048 -print_final_stats=1
            "-dict=${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/blueprint.dict"
            "-artifact_prefix=${fuzz_directory}/"
            "${fuzz_directory}/corpus" "${CMAKE_CURRENT_SOURCE_DIR}/blueprints")
        set_tests_properties(kinetra_i4sim_blueprint_fuzz:smoke PROPERTIES LABELS fuzz TIMEOUT 120)
    endif()
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    # The explain cards (README, "On screen"): nothing on screen without a card, no tour and
    # the debug menu's cards. Needs the presentation library, not a window.
    kinetra_add_doctest(kinetra_i4sim_explain_tests PREFIX kinetra_i4sim_explain
        SOURCES tests/explain_tests.cpp LIBRARIES kinetra_i4sim_presentation kinetra_i4sim_testing)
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
    # The i4sim test helpers (recorder, event counts, showcase files) in tests/include.
    add_library(kinetra_i4sim_testing INTERFACE)
    target_include_directories(kinetra_i4sim_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_i4sim_testing INTERFACE kinetra_i4sim_logic kinetra_lab_testing)
    # The catalog, and the fixtures in tests/ that the catalog does not ship (test-environment).
    target_compile_definitions(kinetra_i4sim_testing
        INTERFACE KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/blueprints"
                  KINETRA_I4SIM_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
    # Explicit benchmark target: comparisons are useful, but too slow for every CTest run.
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
        # Exercise UTF-8 arguments on hosts where the CLI accepts them directly.
        add_test(NAME kinetra_i4sim_benchmark_unicode_log_names COMMAND ${CMAKE_COMMAND}
            "-DBENCHMARK=$<TARGET_FILE:kinetra_i4sim_motion_benchmark>"
            "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/test-environment.json"
            "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/benchmark-unicode"
            -DFIRST_STEM=Étage -DSECOND_STEM=étage
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/benchmark_log_names.cmake")
    endif()
    # i4sim's adapter for kinetra_bench (tools/bench): floors as scenarios, motion settings as
    # variants, one run of the motion benchmark per run; tested here for its own small cases.
    add_library(kinetra_i4sim_bench_adapter STATIC tests/bench_adapter.cpp tests/motion_run.cpp tests/invariants.cpp
        tests/transform.cpp)
    target_link_libraries(kinetra_i4sim_bench_adapter PUBLIC kinetra_i4sim_testing Kinetra::Experiment
        PRIVATE nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_i4sim_bench_adapter_tests PREFIX kinetra_i4sim_bench_adapter
        SOURCES tests/bench_adapter_tests.cpp LIBRARIES kinetra_i4sim_bench_adapter Kinetra::TestArtifacts)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_bench_adapter_tests)
    kinetra_add_doctest(kinetra_i4sim_tests PREFIX kinetra_i4sim
        SOURCES tests/simulation_tests.cpp tests/snapshot_tests.cpp LIBRARIES kinetra_i4sim_testing
            nlohmann_json::nlohmann_json)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_tests)
    kinetra_add_doctest(kinetra_i4sim_golden_tests PREFIX kinetra_i4sim_golden
        SOURCES tests/golden_tests.cpp LIBRARIES kinetra_i4sim_testing)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_golden_tests)
    # Long runs that check movers never touch, on every bundled factory and profile; soak, as
    # they take about a minute in a Release build.
    kinetra_add_doctest(kinetra_i4sim_contact_tests PREFIX kinetra_i4sim_contact
        SOURCES tests/contact_tests.cpp LIBRARIES kinetra_i4sim_testing LABELS soak TIMEOUT 900)
    kinetra_i4sim_bundle_blueprints(kinetra_i4sim_contact_tests)
    # Recorded passing outcomes under pressure; reads its fixtures from tests/.
    kinetra_add_doctest(kinetra_i4sim_pressure_tests PREFIX kinetra_i4sim_pressure
        SOURCES tests/pressure_tests.cpp LIBRARIES kinetra_i4sim_testing)
    # Metamorphic relations on the pressure scenarios: turned, moved and relabeled floors give
    # the same outcome within a tolerance; reads its fixtures from tests/.
    kinetra_add_doctest(kinetra_i4sim_metamorphic_tests PREFIX kinetra_i4sim_metamorphic
        SOURCES tests/metamorphic_tests.cpp LIBRARIES kinetra_i4sim_bench_adapter)
    # The session's controller without a window; reads its blueprints from the source tree.
    kinetra_add_doctest(kinetra_i4sim_controller_tests PREFIX kinetra_i4sim_controller
        SOURCES tests/controller_tests.cpp LIBRARIES kinetra_i4sim_testing)
    # A scripted session of the agent channel (i4sim/control.h, SMB-M87/Kinetra#425).
    kinetra_add_doctest(kinetra_i4sim_control_tests PREFIX kinetra_i4sim_control
        SOURCES tests/control_tests.cpp LIBRARIES kinetra_i4sim_testing Kinetra::Control)
    # Runs the catalog case of kinetra_i4sim_tests from a relocated copy of the executable.
    add_test(NAME kinetra_i4sim_relocation COMMAND ${CMAKE_COMMAND}
        "-DPROBE=$<TARGET_FILE:kinetra_i4sim_tests>"
        "-DRESOURCES=${CMAKE_CURRENT_SOURCE_DIR}/blueprints"
        "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/relocation-test"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/relocation_tests.cmake")
    if(KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
        find_package(SDL2 REQUIRED)
        find_package(OpenGL REQUIRED)
        kinetra_add_doctest(kinetra_i4sim_presentation_tests PREFIX kinetra_i4sim_graphics
            SOURCES tests/presentation_tests.cpp
            LIBRARIES kinetra_i4sim_presentation kinetra_i4sim_testing SDL2::SDL2 OpenGL::GL
            LABELS graphics)
        kinetra_i4sim_bundle_blueprints(kinetra_i4sim_presentation_tests)
    endif()
endif()
