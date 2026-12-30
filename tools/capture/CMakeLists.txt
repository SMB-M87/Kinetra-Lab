find_package(Python3 COMPONENTS Interpreter)
if(BUILD_TESTING AND Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_capture_video_tools
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_capture_video_tools PROPERTIES LABELS unit TIMEOUT 120)
    if(KINETRA_LAB_BUILD_RUNTIME AND TARGET kinetra_evo)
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
        foreach(scene
                "founder:test_the_founder_has_four_children_and_dies_under_a_camera_that_stays"
                "night:test_the_first_night_has_its_fire_and_its_six"
                "ford:test_the_first_stone_comes_over_the_ford_and_starts_a_camp"
                "village:test_the_village_gets_its_house_field_cart_and_mine_in_one_take"
                "sixth:test_the_sixth_night_leaves_eight_of_forty_four_with_grazer_942_among_them"
                "hand:test_the_hand_moves_a_grazer_and_its_flood_puts_out_a_fire"
                "after:test_everybody_nine_minutes_later_comes_from_grazer_942"
                "tree:test_the_drawn_family_tree_is_the_lineage_the_game_gives"
                "fifty:test_the_drawing_of_fifty_families_has_the_ticks_the_game_gives"
                "send:test_the_line_that_is_sent_dies_out_in_the_picture")
            string(REPLACE ":" ";" scene ${scene})
            list(GET scene 0 name)
            list(GET scene 1 case)
            add_test(NAME kinetra_capture_release_${name}
                COMMAND ${Python3_EXECUTABLE} -B -m unittest test_release_story.FilmStory.${case}
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
            set_tests_properties(kinetra_capture_release_${name} PROPERTIES LABELS "unit;release-shot" TIMEOUT 600
                ENVIRONMENT "KINETRA_EVO=$<TARGET_FILE:kinetra_evo>")
        endforeach()
    endif()
endif()

if(NOT KINETRA_LAB_BUILD_RUNTIME)
    return()
endif()

find_package(ZLIB)
if(NOT ZLIB_FOUND)
    message(STATUS "kinetra_capture skipped: zlib was not found")
    return()
endif()

add_library(kinetra_capture_core STATIC src/png.cpp src/stage.cpp src/stills.cpp
    src/scenes/busy_stretch.cpp src/scenes/film.cpp src/scenes/film_chase.cpp src/scenes/film_floor.cpp src/scenes/film_guess.cpp src/scenes/film_launcher.cpp src/scenes/film_night.cpp src/scenes/film_takes.cpp src/scenes/reversi.cpp src/scenes/scenes.cpp src/scenes/shorts.cpp src/scenes/showcase.cpp src/scenes/style.cpp src/scenes/ui_clips.cpp
    src/walkthrough/canvas.cpp src/walkthrough/clip_recorder.cpp src/walkthrough/pointer_path.cpp
    src/walkthrough/walkthrough.cpp)
target_include_directories(kinetra_capture_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_capture_core PUBLIC ZLIB::ZLIB kinetra_sessions PRIVATE kinetra_evo_school)

add_executable(kinetra_capture src/main.cpp)
target_link_libraries(kinetra_capture PRIVATE kinetra_capture_core)
kinetra_i4sim_bundle_blueprints(kinetra_capture)

if(BUILD_TESTING)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:unknown-option kinetra_capture
        "^kinetra_capture: Unknown option --film; see --help" --film out)
    kinetra_lab_add_argument_check(kinetra_capture_arguments:stills-without-directory kinetra_capture
        "^kinetra_capture: --stills needs an output directory" --stills)
    kinetra_add_doctest(kinetra_capture_tests PREFIX kinetra_capture
        SOURCES tests/capture_tests.cpp tests/film_takes_tests.cpp LIBRARIES kinetra_capture_core kinetra_lab_testing)
    kinetra_lab_label_long(kinetra_capture_tests kinetra_capture --test-suite=long)
    target_compile_definitions(kinetra_capture_tests PRIVATE KINETRA_LAB_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    kinetra_i4sim_bundle_blueprints(kinetra_capture_tests)
    if(KINETRA_TEST_GRAPHICS)
        add_test(NAME kinetra_capture_smoke
            COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:kinetra_capture>
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/capture-smoke -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.cmake)
        set_tests_properties(kinetra_capture_smoke PROPERTIES LABELS "graphics;unit;slow")
        kinetra_add_doctest(kinetra_capture_flash_tests PREFIX kinetra_capture_flash
            SOURCES tests/flash_tests.cpp LIBRARIES kinetra_capture_core LABELS graphics)
        kinetra_add_doctest(kinetra_capture_motion_tests PREFIX kinetra_capture_motion
            SOURCES tests/motion_tests.cpp LIBRARIES kinetra_capture_core kinetra_lab_testing LABELS graphics)
        kinetra_i4sim_bundle_blueprints(kinetra_capture_motion_tests)
        kinetra_add_doctest(kinetra_capture_reversi_tests PREFIX kinetra_capture_reversi
            SOURCES tests/reversi_tests.cpp LIBRARIES kinetra_capture_core kinetra_lab_testing LABELS graphics)
        target_compile_definitions(kinetra_capture_reversi_tests PRIVATE
            KINETRA_LAB_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    endif()
endif()
