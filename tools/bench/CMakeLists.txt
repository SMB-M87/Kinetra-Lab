# kinetra_bench: the harness of the optimization track, a composition root over the labs'
# adapters, which live in their test helpers. Experiments are too slow for every CTest run; CTest
# runs the tool's own cases and one small experiment end to end.
find_package(nlohmann_json 3.11 REQUIRED)

# The lab-neutral part: the experiment file and the tables.
add_library(kinetra_bench_core STATIC src/experiment_file.cpp src/tables.cpp)
target_include_directories(kinetra_bench_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_bench_core PUBLIC Kinetra::Experiment PRIVATE nlohmann_json::nlohmann_json)

add_executable(kinetra_bench src/main.cpp)
target_link_libraries(kinetra_bench PRIVATE kinetra_bench_core kinetra_i4sim_bench_adapter
    kinetra_dotio_bench_adapter kinetra_demo_bench_adapter)
kinetra_i4sim_bundle_blueprints(kinetra_bench)

kinetra_add_doctest(kinetra_bench_tests PREFIX kinetra_bench
    SOURCES tests/bench_tests.cpp LIBRARIES kinetra_bench_core kinetra_i4sim_bench_adapter)
kinetra_i4sim_bundle_blueprints(kinetra_bench_tests)
# The experiment files and the standard recording, read from the source tree.
target_compile_definitions(kinetra_bench_tests PRIVATE
    KINETRA_BENCH_EXPERIMENT_DIR="${PROJECT_SOURCE_DIR}/labs/i4sim/experiments")
add_test(NAME kinetra_bench_end_to_end COMMAND ${CMAKE_COMMAND}
    "-DBENCH=$<TARGET_FILE:kinetra_bench>"
    "-DEXPERIMENT=${PROJECT_SOURCE_DIR}/labs/i4sim/experiments/smoke.json"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/end-to-end"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/end_to_end.cmake")
set_tests_properties(kinetra_bench_end_to_end PROPERTIES LABELS unit)
