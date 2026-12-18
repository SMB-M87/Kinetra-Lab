# The unit tests of the tour video's Python tools (tour_text.py, tour_voice.py) and of the
# versions' shots (releases/*/shoot.sh), as one CTest case. They need Python 3 and no voice
# model, and run on Linux, where the video is made; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(BUILD_TESTING AND Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_capture_tour_tools
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_capture_tour_tools PROPERTIES LABELS unit TIMEOUT 120)
    # The v0.3.0 stream grown with Evo, as it will be filmed: it follows the founders' schools,
    # so it tests the choice of scene, not code. Label release-shot: no CI run has it; the release
    # shoot runs it first (releases/v0_3_0/shoot.sh), when the scenes are filmed or picked again.
    if(TARGET kinetra_evo)
        add_test(NAME kinetra_capture_release_stream
            COMMAND ${Python3_EXECUTABLE} -B -m unittest
                test_release_shots.ReleaseShots.test_the_stream_starts_with_a_group_passing_its_rock
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        set_tests_properties(kinetra_capture_release_stream PROPERTIES LABELS "unit;release-shot" TIMEOUT 300
            ENVIRONMENT "KINETRA_EVO=$<TARGET_FILE:kinetra_evo>")
        # The v0.3.0 energy shot's world grown to the minute that turns over in it (#653).
        add_test(NAME kinetra_capture_release_energy
            COMMAND ${Python3_EXECUTABLE} -B -m unittest
                test_release_shots.ReleaseShots.test_the_energy_shot_turns_over_a_minute_with_light_and_catches
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        set_tests_properties(kinetra_capture_release_energy PROPERTIES LABELS "unit;release-shot" TIMEOUT 600
            ENVIRONMENT "KINETRA_EVO=$<TARGET_FILE:kinetra_evo>")
    endif()
endif()

# kinetra_capture renders the screenshots and clip frames of docs/media (README.md).
# It needs the runtime and zlib for its PNG files; without zlib it is skipped.
find_package(ZLIB)
if(NOT ZLIB_FOUND)
    message(STATUS "kinetra_capture skipped: zlib was not found")
    return()
endif()

# A composition root, like the launcher: the scenes start sessions through
# launcher::applications.
add_library(kinetra_capture_core STATIC src/dotio_player.cpp src/png.cpp src/stage.cpp src/stills.cpp
    src/scenes/busy_stretch.cpp src/scenes/launcher_cards.cpp src/scenes/scenes.cpp src/scenes/shorts.cpp src/scenes/showcase.cpp src/scenes/style.cpp src/scenes/ui_clips.cpp
    src/tour/canvas.cpp src/tour/clip_recorder.cpp src/tour/narration.cpp src/tour/pointer_path.cpp
    src/tour/tour.cpp src/tour/tour_script.cpp)
target_include_directories(kinetra_capture_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# The tour points at Evo's tribes, which its school names.
target_link_libraries(kinetra_capture_core PUBLIC ZLIB::ZLIB kinetra_sessions PRIVATE kinetra_evo_school)

add_executable(kinetra_capture src/main.cpp)
target_link_libraries(kinetra_capture PRIVATE kinetra_capture_core)
kinetra_i4sim_bundle_blueprints(kinetra_capture)

if(BUILD_TESTING)
    # The tour refuses these arguments before it opens a window or writes a frame.
    kinetra_lab_add_argument_check(kinetra_capture_arguments:unknown-part kinetra_capture
        "^kinetra_capture: The tour has no part credits" --tour - credits)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:frames-zero kinetra_capture
        "^kinetra_capture: The frame limit must be a positive number, not 0" --tour - --frames 0)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:frames-text kinetra_capture
        "^kinetra_capture: The frame limit must be a positive number, not 12s" --tour - --frames 12s)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:option-without-value kinetra_capture
        "^kinetra_capture: --transcript needs a value" --tour - --transcript)
    # Window-free: the PNG writer, the scene list, the clicked menu rows, the scripted Dotio
    # player and the tour's parts that need no Runtime; the sessions of the tick case need no
    # window.
    kinetra_add_doctest(kinetra_capture_tests PREFIX kinetra_capture
        SOURCES tests/capture_tests.cpp LIBRARIES kinetra_capture_core)
    # The scene-list case checks the committed files and the gallery in the source tree.
    target_compile_definitions(kinetra_capture_tests PRIVATE KINETRA_LAB_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    # The stills case lists i4sim's cards from the catalog beside the test.
    kinetra_i4sim_bundle_blueprints(kinetra_capture_tests)
    if(KINETRA_TEST_GRAPHICS)
        # Renders one screenshot and four clips end to end, one of them for Kinetra's README,
        # so the scripts keep working.
        add_test(NAME kinetra_capture_smoke
            COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:kinetra_capture>
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/capture-smoke -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.cmake)
        # Slow: about 20 seconds on Linux and 40 on Windows, so pull requests leave it to main.
        set_tests_properties(kinetra_capture_smoke PROPERTIES LABELS "graphics;unit;slow")
        # The launcher card mockups (#937), rendered twice by name: 1920 x 1080, the same bytes.
        # About 6 seconds on Linux, so pull requests run it.
        add_test(NAME kinetra_capture_launcher_cards
            COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:kinetra_capture>
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/capture-launcher-cards
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/launcher_cards.cmake)
        set_tests_properties(kinetra_capture_launcher_cards PROPERTIES LABELS "graphics;unit")
        # The flash check of calm mode: each lab's first seconds with CALM MODE on, through the
        # stage (#501).
        kinetra_add_doctest(kinetra_capture_flash_tests PREFIX kinetra_capture_flash
            SOURCES tests/flash_tests.cpp LIBRARIES kinetra_capture_core LABELS graphics)
    endif()
endif()
