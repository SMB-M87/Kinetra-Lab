find_package(nlohmann_json 3.11 REQUIRED)

add_library(kinetra_bench_core STATIC src/comparison.cpp src/experiment_file.cpp src/run_record.cpp src/tables.cpp
    src/tuning.cpp)
target_include_directories(kinetra_bench_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_bench_core PUBLIC Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)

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
    kinetra_dotio_bench_adapter kinetra_demo_bench_adapter kinetra_evo_bench_adapter)
kinetra_i4sim_bundle_blueprints(kinetra_bench)

kinetra_add_doctest(kinetra_bench_tests PREFIX kinetra_bench
    SOURCES tests/bench_tests.cpp tests/comparison_tests.cpp tests/tuning_tests.cpp
    LIBRARIES kinetra_bench_core kinetra_i4sim_bench_adapter)
kinetra_i4sim_bundle_blueprints(kinetra_bench_tests)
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
set_tests_properties(kinetra_bench_end_to_end PROPERTIES LABELS "unit;long")
add_test(NAME kinetra_bench_tune_smoke COMMAND ${CMAKE_COMMAND}
    "-DBENCH=$<TARGET_FILE:kinetra_bench>"
    "-DTUNING=${CMAKE_CURRENT_SOURCE_DIR}/tests/tune-smoke.json"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/tune-smoke"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/tune_smoke.cmake")
set_tests_properties(kinetra_bench_tune_smoke PROPERTIES LABELS "unit;long" TIMEOUT 300)
add_test(NAME kinetra_bench_unmeasured COMMAND ${CMAKE_COMMAND}
    "-DBENCH=$<TARGET_FILE:kinetra_bench>"
    "-DEXPERIMENT=${CMAKE_CURRENT_SOURCE_DIR}/tests/unmeasured.json"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/unmeasured"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/unmeasured.cmake")
set_tests_properties(kinetra_bench_unmeasured PROPERTIES LABELS unit TIMEOUT 120)
add_test(NAME kinetra_bench_filtered COMMAND ${CMAKE_COMMAND}
    "-DBENCH=$<TARGET_FILE:kinetra_bench>"
    "-DEXPERIMENT=${CMAKE_CURRENT_SOURCE_DIR}/tests/filtered.json"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/filtered"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/filtered.cmake")
set_tests_properties(kinetra_bench_filtered PROPERTIES LABELS unit TIMEOUT 120)

foreach(check IN ITEMS "i4sim|steering_contact_s|2" "demo|clearance_shortfall|1")
    string(REPLACE "|" ";" parts "${check}")
    list(GET parts 0 lab)
    list(GET parts 1 metric)
    list(GET parts 2 code)
    add_test(NAME kinetra_bench_guarantee_mutation:${lab} COMMAND ${CMAKE_COMMAND}
        "-DBENCH=$<TARGET_FILE:kinetra_bench>"
        "-DEXPERIMENT=${PROJECT_SOURCE_DIR}/labs/${lab}/experiments/guarantee-mutation-smoke.json"
        -DBASELINE=reciprocal -DGUARANTEED=guaranteed -DMUTATIONS=drop-hard-constraint,minimax-relaxation
        -DEXPECTED_CODE=${code}
        "-DMETRIC=${metric}"
        "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/guarantee-mutation-${lab}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/guarantee_mutation.cmake")
    set_tests_properties(kinetra_bench_guarantee_mutation:${lab} PROPERTIES LABELS "unit;gate" TIMEOUT 900)
endforeach()

add_test(NAME kinetra_bench_reservations_mutation COMMAND ${CMAKE_COMMAND}
    "-DBENCH=$<TARGET_FILE:kinetra_bench>"
    "-DEXPERIMENT=${PROJECT_SOURCE_DIR}/labs/i4sim/experiments/reservations-mutation-smoke.json"
    -DBASELINE=astar -DGUARANTEED=reservations -DMUTATIONS=ignore-others -DMETRIC=planned_conflicts
    -DEXPECTED_CODE=1
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/reservations-mutation"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/guarantee_mutation.cmake")
set_tests_properties(kinetra_bench_reservations_mutation PROPERTIES LABELS "unit;gate" TIMEOUT 900)

foreach(slice IN ITEMS "demo|--seed;1" "dotio|--seed;1" "evo|--seed;1" "i4sim|--seed;1;--scenario;3840x2400")
    string(REPLACE "|" ";" parts "${slice}")
    list(POP_FRONT parts lab)
    add_test(NAME kinetra_bench_standard:${lab}
        COMMAND kinetra_bench run "${PROJECT_SOURCE_DIR}/labs/${lab}/experiments/standard.json" ${parts}
            --output "${CMAKE_CURRENT_BINARY_DIR}/standard-${lab}" --events
            --recorded "${PROJECT_SOURCE_DIR}/labs/${lab}/experiments/standard.recording.csv")
    set_tests_properties(kinetra_bench_standard:${lab} PROPERTIES LABELS "unit;gate" TIMEOUT 600
        PASS_REGULAR_EXPRESSION "Every run equals the recording")
endforeach()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_bench_history
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/history/tests)
    set_tests_properties(kinetra_bench_history PROPERTIES LABELS "unit;long" TIMEOUT 60)
    add_test(NAME kinetra_bench_history_smoke
        COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/history/tests/smoke_history.py
            --bench $<TARGET_FILE:kinetra_bench> --work ${CMAKE_CURRENT_BINARY_DIR}/history-smoke)
    set_tests_properties(kinetra_bench_history_smoke PROPERTIES LABELS "unit;long" TIMEOUT 300)
endif()
