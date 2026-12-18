find_package(nlohmann_json 3.11 REQUIRED)
find_package(Threads REQUIRED)

if(BUILD_TESTING)
    # Header-only helpers (the Fingerprint hash, the PassingTally) for the test suites of every
    # application.
    add_library(kinetra_lab_testing INTERFACE)
    target_include_directories(kinetra_lab_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared/tests/include)
    target_link_libraries(kinetra_lab_testing INTERFACE Kinetra::Simulation)
    target_compile_features(kinetra_lab_testing INTERFACE cxx_std_20)
endif()
# Lab policy shared by the applications (labs/shared): the key binding, the labels and
# limits of the debug-menu and settings rows every application shows, the session base, the
# width of a route line, and numbers from the command line. Header-only. The mechanisms
# behind them are Kinetra's. kinetra_lab/input.h, kinetra_lab/debug.h and
# kinetra_lab/arguments.h are headless; kinetra_lab/settings.h, kinetra_lab/session.h and
# kinetra_lab/route.h use Runtime types, so only presentation targets, which link
# Kinetra::Runtime, may include them.
add_library(kinetra_lab INTERFACE)
target_include_directories(kinetra_lab INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared/include)
target_link_libraries(kinetra_lab INTERFACE Kinetra::Simulation)
target_compile_features(kinetra_lab INTERFACE cxx_std_20)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_lab_tests PREFIX kinetra_lab
        SOURCES shared/tests/shared_tests.cpp LIBRARIES kinetra_lab nlohmann_json::nlohmann_json)
    # The agent channel's flag and headless run (kinetra_lab/control.h), over a real socket.
    kinetra_add_doctest(kinetra_lab_control_tests PREFIX kinetra_lab_control
        SOURCES shared/tests/control_tests.cpp LIBRARIES kinetra_lab Kinetra::Control Threads::Threads)
endif()
# Registers `<name>`: runs `<target> <args> --control-port 0` and drives it over the socket as an
# agent would (`step 1`, `quit`; labs/shared/tests/control_session.py), so each executable's
# `--control-port` path is tested end to end. Python tests run on Linux and macOS, as in tools/.
find_package(Python3 COMPONENTS Interpreter)
set(kinetra_lab_control_session_script ${CMAKE_CURRENT_SOURCE_DIR}/shared/tests/control_session.py)
function(kinetra_lab_add_control_session name target)
    if(BUILD_TESTING AND Python3_Interpreter_FOUND AND NOT WIN32 AND NOT EMSCRIPTEN)
        add_test(NAME ${name} COMMAND ${Python3_EXECUTABLE} -B
            ${kinetra_lab_control_session_script} $<TARGET_FILE:${target}> ${ARGN})
        set_tests_properties(${name} PROPERTIES LABELS unit TIMEOUT 90)
    endif()
endfunction()
# What a program keeps between runs (kinetra_lab/storage.h): stores of named text entries and
# versioned JSON documents on them; and scene files a person edits (kinetra_lab/scene_file.h).
# A library of its own, so file I/O and JSON stay out of kinetra_lab, which logic links: only
# presentation targets and composition roots link it.
# kinetra_lab/guide.h holds the run's store (GuideMemory::store), so every target that
# includes the guide links it too.
# kinetra_lab/saved_settings.h: the settings file of the run's settings (SMB-M87/Kinetra-Lab#475).
# kinetra_lab/run_log.h: `--log` and `--log-level`, and the file of a run's log (SMB-M87/Kinetra#402).
add_library(kinetra_lab_storage STATIC shared/src/storage.cpp shared/src/storage_web.cpp
    shared/src/scene_file.cpp shared/src/saved_settings.cpp shared/src/run_log.cpp)
target_link_libraries(kinetra_lab_storage PUBLIC kinetra_lab nlohmann_json::nlohmann_json)
# utf8_arguments() splits the wide command line with CommandLineToArgvW on Windows.
if(WIN32)
    target_link_libraries(kinetra_lab_storage PRIVATE shell32)
endif()
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_lab_storage_tests PREFIX kinetra_lab_storage
        SOURCES shared/tests/storage_tests.cpp LIBRARIES kinetra_lab_storage)
    # The settings file (kinetra_lab/saved_settings.h): what it saves, round trip, broken files.
    kinetra_add_doctest(kinetra_lab_saved_settings_tests PREFIX kinetra_lab_saved_settings
        SOURCES shared/tests/saved_settings_tests.cpp LIBRARIES kinetra_lab_storage)
    # Scene files (kinetra_lab/scene_file.h): the envelope, strict fields and a person's scenes.
    kinetra_add_doctest(kinetra_lab_scene_file_tests PREFIX kinetra_lab_scene_file
        SOURCES shared/tests/scene_file_tests.cpp LIBRARIES kinetra_lab_storage)
    # The run log's options and file (kinetra_lab/run_log.h).
    kinetra_add_doctest(kinetra_lab_run_log_tests PREFIX kinetra_lab_run_log
        SOURCES shared/tests/run_log_tests.cpp LIBRARIES kinetra_lab_storage Kinetra::TestArtifacts)
endif()
# The web build's page of the storage check (tools/web/web_store.mjs): the run's store keeps an
# entry in the browser's localStorage across a reload. Built by the `web` preset, not packaged.
if(EMSCRIPTEN)
    add_executable(kinetra_lab_web_store_check shared/tests/web_store_check.cpp)
    target_link_libraries(kinetra_lab_web_store_check PRIVATE kinetra_lab_storage)
    kinetra_web_executable(kinetra_lab_web_store_check)
endif()
# The shared guide (kinetra_lab/guide.h) draws with Kinetra's UI kit, so its tests need the
# runtime library, not a window, and keeps the run's store (kinetra_lab_storage).
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_lab_guide_tests PREFIX kinetra_lab_guide
        SOURCES shared/tests/guide_tests.cpp LIBRARIES kinetra_lab_storage Kinetra::Runtime)
    # With a window: the guide follows the Runtime's theme.
    if(KINETRA_TEST_GRAPHICS)
        kinetra_add_doctest(kinetra_lab_guide_graphics_tests PREFIX kinetra_lab_guide_graphics
            SOURCES shared/tests/guide_graphics_tests.cpp LIBRARIES kinetra_lab_storage Kinetra::Runtime
            LABELS graphics)
    endif()
endif()
add_subdirectory(demo)
add_subdirectory(dotio)
add_subdirectory(i4sim)
# Every set of colors that carries meaning in a lab passes Kinetra's color-vision check
# (SMB-M87/Kinetra-Lab#501); one case per lab and set.
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_lab_palette_tests PREFIX kinetra_lab_palette
        SOURCES shared/tests/palette_tests.cpp LIBRARIES kinetra_demo_presentation kinetra_dotio_presentation
            kinetra_i4sim_presentation kinetra_evo_presentation)
endif()
add_subdirectory(evo)
