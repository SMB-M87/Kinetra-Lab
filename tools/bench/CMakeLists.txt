# kinetra_bench: the harness of the optimization track, a composition root over the labs'
# adapters, which live in their test helpers. Experiments are too slow for every CTest run; CTest
# runs the tool's own cases and one small experiment end to end.
find_package(nlohmann_json 3.11 REQUIRED)

# The lab-neutral part: the experiment file and the tables.
add_library(kinetra_bench_core STATIC src/comparison.cpp src/experiment_file.cpp src/run_record.cpp src/tables.cpp
    src/tuning.cpp)
target_include_directories(kinetra_bench_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_bench_core PUBLIC Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)

# The commits the tool is built from, for run.json: written at every build, and rewritten only when
# one changed, so that only main.cpp recompiles then.
set(bench_build_info "${CMAKE_CURRENT_BINARY_DIR}/generated/bench_build_info.h")
add_custom_target(kinetra_bench_build_info
    COMMAND ${CMAKE_COMMAND} "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}" "-DOUTPUT=${bench_build_info}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/build_info.cmake"
    BYPRODUCTS "${bench_build_info}"
    COMMENT "Recording the commits of kinetra_bench's build"
    VERBATIM)

add_executable(kinetra_bench src/main.cpp)
add_dependencies(kinetra_bench kinetra_bench_build_info)
target_include_directories(kinetra_bench PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(kinetra_bench PRIVATE "KINETRA_BENCH_BUILD_TYPE=\"$<IF:$<CONFIG:>,unknown,$<CONFIG>>\"")
target_link_libraries(kinetra_bench PRIVATE kinetra_bench_core kinetra_i4sim_bench_adapter
    kinetra_dotio_bench_adapter kinetra_demo_bench_adapter)
kinetra_i4sim_bundle_blueprints(kinetra_bench)

kinetra_add_doctest(kinetra_bench_tests PREFIX kinetra_bench
    SOURCES tests/bench_tests.cpp tests/comparison_tests.cpp tests/tuning_tests.cpp
    LIBRARIES kinetra_bench_core kinetra_i4sim_bench_adapter)
kinetra_i4sim_bundle_blueprints(kinetra_bench_tests)
# The experiment files and the standard recording, read from the source tree.
target_compile_definitions(kinetra_bench_tests PRIVATE
    KINETRA_BENCH_EXPERIMENT_DIR="${PROJECT_SOURCE_DIR}/labs/i4sim/experiments"
    KINETRA_BENCH_TOOL_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME kinetra_bench_end_to_end COMMAND ${CMAKE_COMMAND}
    "-DBENCH=$<TARGET_FILE:kinetra_bench>"
    "-DEXPERIMENT=${PROJECT_SOURCE_DIR}/labs/i4sim/experiments/smoke.json"
    "-DCOMPARISON=${PROJECT_SOURCE_DIR}/labs/i4sim/experiments/comparison-smoke.json"
    "-DCONVERGENCE=${PROJECT_SOURCE_DIR}/labs/i4sim/experiments/convergence-smoke.json"
    "-DVIOLATION=${CMAKE_CURRENT_SOURCE_DIR}/tests/violation.json"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/end-to-end"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/end_to_end.cmake")
set_tests_properties(kinetra_bench_end_to_end PROPERTIES LABELS unit)
# The smoke of `tune` (#248): one Dotio force over two generations, twice; never a full tuning.
add_test(NAME kinetra_bench_tune_smoke COMMAND ${CMAKE_COMMAND}
    "-DBENCH=$<TARGET_FILE:kinetra_bench>"
    "-DTUNING=${CMAKE_CURRENT_SOURCE_DIR}/tests/tune-smoke.json"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/tune-smoke"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/tune_smoke.cmake")
set_tests_properties(kinetra_bench_tune_smoke PROPERTIES LABELS unit TIMEOUT 300)

# The mutation check of the guarantee gates (#245, step 9): per lab, the smoke of its
# guarantee-mutation.json, in which the guarantee passes the contact gate and each deliberate fault
# in it (kinetra::GuaranteeMutation) fails it; a few seconds each in Release. The full check, thirty
# seeds, runs by hand. On a runner i4sim's takes 23 s in CI's build, 165 s under the sanitizers
# and some 300 s with coverage counters, hence the limit of 900 s.
foreach(check IN ITEMS "i4sim|steering_contact_s" "demo|agent_contact_episodes")
    string(REPLACE "|" ";" parts "${check}")
    list(GET parts 0 lab)
    list(GET parts 1 metric)
    add_test(NAME kinetra_bench_guarantee_mutation:${lab} COMMAND ${CMAKE_COMMAND}
        "-DBENCH=$<TARGET_FILE:kinetra_bench>"
        "-DEXPERIMENT=${PROJECT_SOURCE_DIR}/labs/${lab}/experiments/guarantee-mutation-smoke.json"
        -DBASELINE=reciprocal -DGUARANTEED=guaranteed -DMUTATIONS=drop-hard-constraint,minimax-relaxation
        "-DMETRIC=${metric}"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/guarantee-mutation-${lab}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/guarantee_mutation.cmake")
    set_tests_properties(kinetra_bench_guarantee_mutation:${lab} PROPERTIES LABELS unit TIMEOUT 900)
endforeach()

# One cheap slice of each lab's standard experiment against its committed recording, so that
# every pull request keeps the recordings bit for bit: seed 1 of Demo's and Dotio's, and seed 1
# on the 3840x2400 floor of i4sim's, about a second each in Release. The whole experiments run
# by hand ("Every run equals the recording"), and Dotio's also as a soak test on main.
foreach(slice IN ITEMS "demo|--seed;1" "dotio|--seed;1" "i4sim|--seed;1;--scenario;3840x2400")
    string(REPLACE "|" ";" parts "${slice}")
    list(POP_FRONT parts lab)
    add_test(NAME kinetra_bench_standard:${lab}
        COMMAND kinetra_bench run "${PROJECT_SOURCE_DIR}/labs/${lab}/experiments/standard.json" ${parts}
            --output "${CMAKE_CURRENT_BINARY_DIR}/standard-${lab}" --events
            --recorded "${PROJECT_SOURCE_DIR}/labs/${lab}/experiments/standard.recording.csv")
    set_tests_properties(kinetra_bench_standard:${lab} PROPERTIES LABELS unit TIMEOUT 600
        PASS_REGULAR_EXPRESSION "Every run equals the recording")
endforeach()

# The experiment history of /bench/ (tools/bench/history, #531): the unit tests of its three
# scripts, and their run on each lab's smoke.json, which also checks that every column
# charts.json charts is in its lab's runs.csv. They need Python 3 and git and run on Linux, where
# CI records the history; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_bench_history
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/history/tests)
    set_tests_properties(kinetra_bench_history PROPERTIES LABELS unit TIMEOUT 60)
    add_test(NAME kinetra_bench_history_smoke
        COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/history/tests/smoke_history.py
            --bench $<TARGET_FILE:kinetra_bench> --work ${CMAKE_CURRENT_BINARY_DIR}/history-smoke)
    set_tests_properties(kinetra_bench_history_smoke PROPERTIES LABELS unit TIMEOUT 300)
endif()
