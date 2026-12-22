find_package(Python3 COMPONENTS Interpreter)
if(BUILD_TESTING AND Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_capture_tour_tools
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_capture_tour_tools PROPERTIES LABELS unit TIMEOUT 120)
    if(TARGET kinetra_evo)
        add_test(NAME kinetra_capture_release_stream
            COMMAND ${Python3_EXECUTABLE} -B -m unittest
                test_release_shots.ReleaseShots.test_the_stream_starts_with_a_group_passing_its_rock
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        set_tests_properties(kinetra_capture_release_stream PROPERTIES LABELS "unit;release-shot" TIMEOUT 300
            ENVIRONMENT "KINETRA_EVO=$<TARGET_FILE:kinetra_evo>")
        add_test(NAME kinetra_capture_release_energy
            COMMAND ${Python3_EXECUTABLE} -B -m unittest
                test_release_shots.ReleaseShots.test_the_energy_shot_turns_over_a_minute_with_light_and_catches
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        set_tests_properties(kinetra_capture_release_energy PROPERTIES LABELS "unit;release-shot" TIMEOUT 600
            ENVIRONMENT "KINETRA_EVO=$<TARGET_FILE:kinetra_evo>")
    endif()
endif()

find_package(ZLIB)
if(NOT ZLIB_FOUND)
    message(STATUS "kinetra_capture skipped: zlib was not found")
    return()
endif()

add_library(kinetra_capture_core STATIC src/dotio_player.cpp src/png.cpp src/stage.cpp src/stills.cpp
    src/scenes/busy_stretch.cpp src/scenes/launcher_cards.cpp src/scenes/scenes.cpp src/scenes/shorts.cpp src/scenes/showcase.cpp src/scenes/style.cpp src/scenes/ui_clips.cpp
    src/tour/canvas.cpp src/tour/clip_recorder.cpp src/tour/narration.cpp src/tour/pointer_path.cpp
    src/tour/tour.cpp src/tour/tour_script.cpp)
target_include_directories(kinetra_capture_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_capture_core PUBLIC ZLIB::ZLIB kinetra_sessions PRIVATE kinetra_evo_school)

add_executable(kinetra_capture src/main.cpp)
target_link_libraries(kinetra_capture PRIVATE kinetra_capture_core)
kinetra_i4sim_bundle_blueprints(kinetra_capture)

if(BUILD_TESTING)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:unknown-part kinetra_capture
        "^kinetra_capture: The tour has no part credits" --tour - credits)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:frames-zero kinetra_capture
        "^kinetra_capture: The frame limit must be a positive number, not 0" --tour - --frames 0)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:frames-text kinetra_capture
        "^kinetra_capture: The frame limit must be a positive number, not 12s" --tour - --frames 12s)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:option-without-value kinetra_capture
        "^kinetra_capture: --transcript needs a value" --tour - --transcript)
    kinetra_add_doctest(kinetra_capture_tests PREFIX kinetra_capture
        SOURCES tests/capture_tests.cpp LIBRARIES kinetra_capture_core)
    target_compile_definitions(kinetra_capture_tests PRIVATE KINETRA_LAB_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    kinetra_i4sim_bundle_blueprints(kinetra_capture_tests)
    if(KINETRA_TEST_GRAPHICS)
        add_test(NAME kinetra_capture_smoke
            COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:kinetra_capture>
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/capture-smoke -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.cmake)
        set_tests_properties(kinetra_capture_smoke PROPERTIES LABELS "graphics;unit;slow")
        add_test(NAME kinetra_capture_launcher_cards
            COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:kinetra_capture>
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/capture-launcher-cards
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/launcher_cards.cmake)
        set_tests_properties(kinetra_capture_launcher_cards PROPERTIES LABELS "graphics;unit")
        kinetra_add_doctest(kinetra_capture_flash_tests PREFIX kinetra_capture_flash
            SOURCES tests/flash_tests.cpp LIBRARIES kinetra_capture_core LABELS graphics)
        kinetra_add_doctest(kinetra_capture_motion_tests PREFIX kinetra_capture_motion
            SOURCES tests/motion_tests.cpp LIBRARIES kinetra_capture_core LABELS graphics)
    endif()
endif()
