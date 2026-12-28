add_library(kinetra_skatepark_logic src/builder.cpp src/frame_room.cpp src/grass.cpp src/lines.cpp
    src/offers.cpp src/park.cpp src/park_change.cpp src/parts.cpp src/picture_detail.cpp
    src/pieces.cpp src/pilot.cpp src/reference_park.cpp src/rider.cpp src/rider_pose.cpp src/riders.cpp
    src/riders_by_time.cpp src/shown_riders.cpp src/surroundings.cpp src/tricks.cpp src/watch_controls.cpp)
target_compile_features(kinetra_skatepark_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_skatepark_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_skatepark_logic PUBLIC Kinetra::Simulation kinetra_lab)
add_library(kinetra_skatepark_saves src/park_file.cpp src/park_shelf.cpp src/unsaved_park.cpp)
target_link_libraries(kinetra_skatepark_saves PUBLIC kinetra_skatepark_logic kinetra_lab_storage)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_skatepark_tests PREFIX kinetra_skatepark
        SOURCES tests/builder_tests.cpp tests/control_tests.cpp tests/first_minute_tests.cpp
            tests/grass_tests.cpp tests/on_the_board_tests.cpp tests/park_change_tests.cpp tests/parts_tests.cpp tests/park_tests.cpp
            tests/picture_detail_tests.cpp tests/pieces_tests.cpp tests/reference_park_tests.cpp
            tests/rider_pose_tests.cpp tests/rider_tests.cpp tests/riders_by_time_tests.cpp tests/riders_tests.cpp
            tests/shown_riders_tests.cpp tests/trick_tests.cpp
        LIBRARIES kinetra_skatepark_logic Kinetra::Control)
    kinetra_lab_label_long(kinetra_skatepark_tests kinetra_skatepark --test-suite=long)
    kinetra_lab_start_first(
        "kinetra_skatepark:A rider comes to rest where a way leads on: on level ground, or facing a line")
    kinetra_add_doctest(kinetra_skatepark_hole_tests PREFIX kinetra_skatepark_holes
        SOURCES tests/hole_tests.cpp LIBRARIES kinetra_skatepark_logic LABELS slow TIMEOUT 600)
    kinetra_add_doctest(kinetra_skatepark_riders_tests PREFIX kinetra_skatepark_riders
        SOURCES tests/riders_soak_tests.cpp LIBRARIES kinetra_skatepark_logic Kinetra::Experiment
        LABELS soak TIMEOUT 2400)
    kinetra_add_doctest(kinetra_skatepark_stays_tests PREFIX kinetra_skatepark_stays
        SOURCES tests/stays_soak_tests.cpp LIBRARIES kinetra_skatepark_saves Kinetra::Experiment
        LABELS soak TIMEOUT 2400 ALONE SKIP "counted in a release build on Linux only")
    kinetra_add_doctest(kinetra_skatepark_park_file_tests PREFIX kinetra_skatepark_park_file
        SOURCES tests/park_file_tests.cpp tests/park_shelf_tests.cpp tests/unsaved_park_tests.cpp
        LIBRARIES kinetra_skatepark_saves Kinetra::Control)
    target_compile_definitions(kinetra_skatepark_park_file_tests PRIVATE
        SKATEPARK_TEST_RECORDS="${CMAKE_CURRENT_SOURCE_DIR}/tests/records")
endif()
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_skatepark_presentation src/presentation/appearance.cpp
        src/presentation/board_turn.cpp src/presentation/build_bar.cpp src/presentation/build_camera.cpp
        src/presentation/build_ghost.cpp src/presentation/build_mode.cpp src/presentation/crowd.cpp
        src/presentation/murals.cpp src/presentation/paints.cpp src/presentation/park_files.cpp
        src/presentation/park_model.cpp src/presentation/parks_screen.cpp
        src/presentation/ride_camera.cpp src/presentation/ride_screen.cpp src/presentation/ride_sound.cpp
        src/presentation/rider_model.cpp src/presentation/screen_parts.cpp
        src/presentation/screen_words.cpp src/presentation/session.cpp
        src/presentation/skateboard.cpp src/presentation/surroundings_model.cpp
        src/presentation/top_view.cpp src/presentation/trick_line.cpp src/presentation/watch_camera.cpp
        src/presentation/watch_screen.cpp src/presentation/watch_session.cpp)
    target_link_libraries(kinetra_skatepark_presentation
        PUBLIC kinetra_skatepark_saves kinetra_lab Kinetra::Runtime)
    if(BUILD_TESTING)
        kinetra_add_doctest(kinetra_skatepark_play_tests PREFIX kinetra_skatepark_play
            SOURCES tests/board_turn_tests.cpp tests/build_screen_tests.cpp tests/gif_finger_tests.cpp tests/look_tests.cpp
                tests/parks_screen_tests.cpp
                tests/parks_sharing_tests.cpp
                tests/play_tests.cpp tests/ride_sound_tests.cpp tests/rider_model_tests.cpp tests/unsaved_offer_tests.cpp
            LIBRARIES kinetra_skatepark_presentation kinetra_lab_testing)
        target_compile_definitions(kinetra_skatepark_play_tests PRIVATE
            SKATEPARK_TEST_RECORDS="${CMAKE_CURRENT_SOURCE_DIR}/tests/records")
        kinetra_lab_label_long(kinetra_skatepark_play_tests kinetra_skatepark_play --test-suite=long)
        kinetra_add_doctest(kinetra_skatepark_watch_tests PREFIX kinetra_skatepark_watch
            SOURCES tests/built_parks_tests.cpp tests/watch_riders_tests.cpp tests/watch_tests.cpp
                tests/watch_use_tests.cpp
            LIBRARIES kinetra_skatepark_presentation kinetra_lab_testing)
        kinetra_lab_label_long(kinetra_skatepark_watch_tests kinetra_skatepark_watch --test-suite=long)
        kinetra_add_doctest(kinetra_skatepark_watch_soak_tests PREFIX kinetra_skatepark_watch_soak
            SOURCES tests/built_parks_soak_tests.cpp tests/watch_soak_tests.cpp
            LIBRARIES kinetra_skatepark_presentation kinetra_lab_testing
            LABELS soak TIMEOUT 2400)
    endif()
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    kinetra_add_doctest(kinetra_skatepark_presentation_tests PREFIX kinetra_skatepark_graphics
        SOURCES tests/presentation_tests.cpp tests/screen_draws_tests.cpp tests/watch_picture_tests.cpp
        LIBRARIES kinetra_skatepark_presentation kinetra_lab_testing
        LABELS graphics)
endif()
add_executable(kinetra_skatepark src/main.cpp)
target_link_libraries(kinetra_skatepark PRIVATE kinetra_skatepark_logic kinetra_lab_storage
    Kinetra::Control)
kinetra_executable_icon(kinetra_skatepark)
if(KINETRA_BUILD_RUNTIME)
    target_compile_definitions(kinetra_skatepark PRIVATE SKATEPARK_RUNTIME)
    target_link_libraries(kinetra_skatepark PRIVATE kinetra_skatepark_presentation)
endif()
kinetra_lab_add_smoke(skatepark kinetra_skatepark)
kinetra_lab_add_smoke(skatepark-watch kinetra_skatepark --watch)
kinetra_lab_add_smoke(skatepark-watch-by-frame-time kinetra_skatepark --watch --riders auto)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:frames-text kinetra_skatepark
    "^Invalid frame count" --frames abc)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:unknown kinetra_skatepark
    "^Usage: kinetra_skatepark" --unknown)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:usage-watch kinetra_skatepark
    "--riders N.auto . --watch .--riders auto.. .--frames N" --unknown)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:parts-frames kinetra_skatepark
    "^--parts prints without a window" --parts --frames 3)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:parts-watch kinetra_skatepark
    "^--parts prints without a window" --parts --watch)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:parts-riders kinetra_skatepark
    "^--parts prints without a window" --parts --riders 3)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:parts-riders-auto kinetra_skatepark
    "^--parts prints without a window" --parts --riders auto)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:watch-riders kinetra_skatepark
    "^--watch brings its own riders" --watch --riders 3)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:riders-text kinetra_skatepark
    "^Invalid number of riders" --riders many)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:riders-none kinetra_skatepark
    "^Invalid number of riders" --riders 0)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:riders-crowd kinetra_skatepark
    "^Invalid number of riders" --riders 17)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:riders-replay kinetra_skatepark
    "^--control-port and --replay run without a window" --riders 3 --replay none)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:riders-auto-replay kinetra_skatepark
    "^--control-port and --replay run without a window" --riders auto --replay none)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:parts kinetra_skatepark
    "bowl: concrete.*Parts: 30" --parts)
kinetra_lab_add_control_session(kinetra_skatepark_control_session kinetra_skatepark)
kinetra_lab_add_record_session(kinetra_skatepark_control_record_session kinetra_skatepark)
kinetra_lab_add_replay(kinetra_skatepark_control_replay:first-ride kinetra_skatepark
    labs/skatepark/tests/records/first-ride.run 1200)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:control-port-text kinetra_skatepark
    "^Invalid control port: abc" --control-port abc)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:control-port-parts kinetra_skatepark
    "^--control-port and --replay run without a window" --control-port 0 --parts)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:replay-missing kinetra_skatepark
    "^Cannot read the run record" --replay missing.run)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:to-without-replay kinetra_skatepark
    "^--to TICK is for --replay FILE" --to 5)
