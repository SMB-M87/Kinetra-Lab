cmake_minimum_required(VERSION 3.16)
project(KinetraLab LANGUAGES C CXX)
include(CTest)
option(KINETRA_LAB_BUILD_RUNTIME "Build graphical applications and launcher" ON)
option(KINETRA_TEST_GRAPHICS "Enable tests requiring an OpenGL context" OFF)
option(KINETRA_LAB_WARNINGS "Compile Lab targets with the extended warning set" OFF)
# Every Lab target is warning-free; the name is older than that and stays, so a build
# directory keeps its cached choice.
option(KINETRA_LAB_WARNING_FREE_AS_ERRORS "Treat Lab warnings as errors (requires KINETRA_LAB_WARNINGS)" ON)
option(KINETRA_LAB_FUZZ "Build the libFuzzer targets (Clang only; the fuzz preset)" OFF)
set(KINETRA_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/Kinetra" CACHE PATH "Kinetra source checkout")
if(NOT EXISTS "${KINETRA_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Kinetra source missing: initialize external/Kinetra or set KINETRA_SOURCE_DIR to a local checkout")
endif()
if(CMAKE_CROSSCOMPILING AND WIN32)
    include(cmake/WindowsDependencies.cmake)
endif()
# The web build (the `web` preset): SDL2 and WebGL come from Emscripten's ports through
# Kinetra (cmake/KinetraWeb.cmake there); nlohmann_json is fetched, as for Windows.
if(EMSCRIPTEN)
    include(cmake/FetchJson.cmake)
endif()
set(KINETRA_BUILD_RUNTIME ${KINETRA_LAB_BUILD_RUNTIME} CACHE BOOL "" FORCE)
# Fuzz targets need libFuzzer, which only Clang ships. Without it the option only warns, so a
# compiler without libFuzzer skips the targets and their smoke tests instead of failing.
# Everything, Kinetra included, gets libFuzzer's coverage instrumentation; the sanitizers come
# from the preset's flags.
set(KINETRA_LAB_FUZZ_TARGETS OFF)
if(KINETRA_LAB_FUZZ)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS -fsanitize=fuzzer)
    check_cxx_source_compiles([[
        #include <cstddef>
        #include <cstdint>
        extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *, std::size_t) { return 0; }]]
        KINETRA_LAB_HAS_LIBFUZZER)
    unset(CMAKE_REQUIRED_FLAGS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND KINETRA_LAB_HAS_LIBFUZZER)
        set(KINETRA_LAB_FUZZ_TARGETS ON)
        add_compile_options(-fsanitize=fuzzer-no-link)
    else()
        message(WARNING "KINETRA_LAB_FUZZ needs Clang with libFuzzer (-fsanitize=fuzzer); "
            "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} has none, so the fuzz targets are skipped")
    endif()
endif()
# Core tests run independently of Lab's CTest suites.
set(lab_testing ${BUILD_TESTING})
set(BUILD_TESTING OFF)
add_subdirectory("${KINETRA_SOURCE_DIR}" kinetra-core)
set(BUILD_TESTING ${lab_testing})

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
# Registers a bounded run of a graphical executable, `<target> <args> --data memory
# --frames 120`, as the CTest entry `kinetra_smoke:<name>` with the label `graphics`. It passes
# when the program starts, draws 120 frames and exits with 0, so the graphics preset and CI
# start every executable once. `--data memory` keeps the run's store in memory, so a smoke run
# neither reads nor writes a person's saved data. With KINETRA_ARTIFACTS set when CMake
# configures, as CI sets it (.agents/README.md#verification-in-lab), the run also writes its
# log with `--log $KINETRA_ARTIFACTS/kinetra_smoke.<name>`, which CI keeps when the job fails.
# A no-op unless graphics tests are on.
# Sets `variable` to the `--log` arguments of the smoke run `name` (kinetra_lab_add_smoke), or to
# nothing when KINETRA_ARTIFACTS is unset or empty; for a smoke run registered with add_test.
function(kinetra_lab_smoke_log name variable)
    set(log)
    if(NOT "$ENV{KINETRA_ARTIFACTS}" STREQUAL "")
        set(log --log "$ENV{KINETRA_ARTIFACTS}/kinetra_smoke.${name}")
    endif()
    set(${variable} ${log} PARENT_SCOPE)
endfunction()
function(kinetra_lab_add_smoke name target)
    if(BUILD_TESTING AND KINETRA_LAB_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
        kinetra_lab_smoke_log(${name} log)
        add_test(NAME kinetra_smoke:${name}
            COMMAND $<TARGET_FILE:${target}> ${ARGN} --data memory --frames 120 ${log})
        set_tests_properties(kinetra_smoke:${name} PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
    endif()
endfunction()
# Registers `<target> <args>` as the CTest entry `<name>`, which passes when the output holds
# `expected`: a check of an executable's command line. The arguments must be ones the program
# refuses before it opens a window, so the check runs without one.
function(kinetra_lab_add_argument_check name target expected)
    if(BUILD_TESTING)
        add_test(NAME ${name} COMMAND $<TARGET_FILE:${target}> ${ARGN})
        set_tests_properties(${name} PROPERTIES
            LABELS unit TIMEOUT 30 PASS_REGULAR_EXPRESSION "${expected}")
    endif()
endfunction()
# Registers the CTest entry `<name>`: `<target> <args> <option> FILE` with a copy of `file` in
# folders named outside ASCII, which passes when each run exits with `code` and its output holds
# `expected`, so the program read the file (labs/shared/tests/non_ascii_arguments.cmake, #925).
# The arguments must stop the program before it opens a window.
function(kinetra_lab_add_non_ascii_file name target option file code expected)
    if(BUILD_TESTING)
        string(MAKE_C_IDENTIFIER "${name}" work)
        add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:${target}>"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/non-ascii/${work}" "-DOPTION=${option}" "-DFILE=${file}"
            "-DCODE=${code}" "-DEXPECTED=${expected}" "-DARGS=${ARGN}"
            -P "${KinetraLab_SOURCE_DIR}/labs/shared/tests/non_ascii_arguments.cmake")
        set_tests_properties(${name} PROPERTIES LABELS unit TIMEOUT 60)
    endif()
endfunction()
# The same for a folder: `<target> <args> <option> DIR` with DIR in a folder named outside ASCII
# passes when it exits with 0 and leaves `kept` in DIR. With `window` ON the run opens one, so
# the check is a graphics test and a no-op unless graphics tests are on.
function(kinetra_lab_add_non_ascii_folder name target option kept window)
    if(window AND NOT (KINETRA_LAB_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS))
        return()
    endif()
    if(BUILD_TESTING)
        string(MAKE_C_IDENTIFIER "${name}" work)
        add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:${target}>"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/non-ascii/${work}" "-DOPTION=${option}" "-DKEPT=${kept}"
            "-DARGS=${ARGN}" -P "${KinetraLab_SOURCE_DIR}/labs/shared/tests/non_ascii_arguments.cmake")
        if(window)
            set_tests_properties(${name} PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
        else()
            set_tests_properties(${name} PROPERTIES LABELS unit TIMEOUT 120)
        endif()
    endif()
endfunction()
# Application CMake uses this local switch for its existing presentation targets.
set(KINETRA_BUILD_RUNTIME ${KINETRA_LAB_BUILD_RUNTIME})
add_subdirectory(labs)
if(KINETRA_LAB_BUILD_RUNTIME AND NOT TARGET Kinetra::Launcher)
    message(FATAL_ERROR "Kinetra checkout must supply Kinetra::Launcher; update external/Kinetra or set KINETRA_SOURCE_DIR to an updated checkout")
endif()
add_subdirectory(launcher)
if(KINETRA_LAB_BUILD_RUNTIME)
    add_subdirectory(tools/capture)
endif()
if(BUILD_TESTING)
    # kinetra_bench runs the labs' adapters, which live in their test helpers.
    add_subdirectory(tools/bench)
    add_subdirectory(tools/verify)
    add_subdirectory(tools/math_check)
    add_subdirectory(tools/tidy)
    add_subdirectory(tools/coverage)
    add_subdirectory(tools/progress)
    add_subdirectory(tools/ci)
    add_subdirectory(tools/evo_observe)
    # tools/cloud_setup.sh in a scratch copy: bash, so not on Windows.
    if(NOT WIN32)
        add_test(NAME kinetra_lab_cloud_setup
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/tests/check_cloud_setup.sh)
        set_tests_properties(kinetra_lab_cloud_setup PROPERTIES LABELS unit TIMEOUT 30)
    endif()
endif()

# Lab warnings use Kinetra's warning set (cmake/KinetraWarnings.cmake). Every compiled Lab
# target is warning-free, so they are errors unless KINETRA_LAB_WARNING_FREE_AS_ERRORS is off:
# labs/ holds the applications and the suite of labs/shared (kinetra_lab_tests; the shared
# headers compile in every application and the launcher), launcher/ the bundled launcher.
if(KINETRA_LAB_WARNINGS)
    set(lab_warning_mode)
    if(KINETRA_LAB_WARNING_FREE_AS_ERRORS)
        set(lab_warning_mode AS_ERRORS)
    endif()
    kinetra_directory_warnings(${CMAKE_CURRENT_SOURCE_DIR}/labs RECURSE ${lab_warning_mode})
    kinetra_directory_warnings(${CMAKE_CURRENT_SOURCE_DIR}/launcher RECURSE ${lab_warning_mode})
    if(KINETRA_LAB_BUILD_RUNTIME)
        kinetra_directory_warnings(${CMAKE_CURRENT_SOURCE_DIR}/tools/capture ${lab_warning_mode})
    endif()
    if(BUILD_TESTING)
        kinetra_directory_warnings(${CMAKE_CURRENT_SOURCE_DIR}/tools/bench ${lab_warning_mode})
    endif()
endif()
