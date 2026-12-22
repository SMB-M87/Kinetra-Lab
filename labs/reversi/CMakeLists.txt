add_library(kinetra_reversi_logic
    src/board.cpp src/evaluation.cpp src/game.cpp src/insight.cpp src/ladder.cpp src/match.cpp
    src/opponents.cpp src/replay.cpp src/review.cpp src/search.cpp)
target_compile_features(kinetra_reversi_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_reversi_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_reversi_logic PUBLIC Kinetra::Simulation kinetra_lab)
if(BUILD_TESTING)
    add_library(kinetra_reversi_testing INTERFACE)
    target_include_directories(kinetra_reversi_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_reversi_testing INTERFACE kinetra_reversi_logic)
    kinetra_add_doctest(kinetra_reversi_tests PREFIX kinetra_reversi
        SOURCES tests/answer_tests.cpp tests/board_tests.cpp tests/evaluation_tests.cpp tests/game_tests.cpp
            tests/insight_tests.cpp tests/match_tests.cpp tests/opponents_tests.cpp tests/othello_tests.cpp
            tests/replay_tests.cpp tests/review_tests.cpp tests/take_back_tests.cpp
            tests/tally_tests.cpp
        LIBRARIES kinetra_reversi_testing)
    kinetra_lab_label_long(kinetra_reversi_tests kinetra_reversi --test-suite=long)
    kinetra_add_doctest(kinetra_reversi_perft_tests PREFIX kinetra_reversi_perft
        SOURCES tests/perft_tests.cpp LIBRARIES kinetra_reversi_testing LABELS slow TIMEOUT 600)
    kinetra_add_doctest(kinetra_reversi_ladder_tests PREFIX kinetra_reversi_ladder
        SOURCES tests/ladder_tests.cpp LIBRARIES kinetra_reversi_testing LABELS soak TIMEOUT 1800)
endif()
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_reversi_presentation src/presentation/effects.cpp
        src/presentation/end_screen.cpp src/presentation/game_files.cpp
        src/presentation/games_screen.cpp src/presentation/insight.cpp
        src/presentation/insight_view.cpp src/presentation/ladder_file.cpp
        src/presentation/layout.cpp src/presentation/screen.cpp
        src/presentation/session.cpp src/presentation/table.cpp)
    target_link_libraries(kinetra_reversi_presentation
        PUBLIC kinetra_reversi_logic kinetra_lab kinetra_lab_storage Kinetra::Runtime)
    add_executable(kinetra_reversi src/main.cpp)
    target_link_libraries(kinetra_reversi PRIVATE kinetra_reversi_presentation kinetra_lab_storage)
    kinetra_executable_icon(kinetra_reversi)
    if(BUILD_TESTING)
        kinetra_add_doctest(kinetra_reversi_play_tests PREFIX kinetra_reversi_play
            SOURCES tests/ladder_file_tests.cpp tests/table_tests.cpp tests/layout_tests.cpp tests/session_tests.cpp
                tests/effects_tests.cpp tests/game_files_tests.cpp tests/games_screen_tests.cpp
                tests/insight_view_tests.cpp tests/look_back_tests.cpp
            LIBRARIES kinetra_reversi_presentation kinetra_reversi_testing kinetra_lab_testing)
        kinetra_lab_label_long(kinetra_reversi_play_tests kinetra_reversi_play --test-suite=long)
        kinetra_add_doctest(kinetra_reversi_thinking_tests PREFIX kinetra_reversi_thinking
            SOURCES tests/thinking_tests.cpp
            LIBRARIES kinetra_reversi_presentation kinetra_reversi_testing LABELS slow TIMEOUT 1800)
        if(KINETRA_TEST_GRAPHICS)
            kinetra_add_doctest(kinetra_reversi_presentation_tests PREFIX kinetra_reversi_graphics
                SOURCES tests/presentation_tests.cpp
                LIBRARIES kinetra_reversi_presentation kinetra_reversi_testing LABELS graphics)
        endif()
    endif()
    kinetra_lab_add_argument_check(kinetra_reversi_arguments:frames-text kinetra_reversi
        "^Reversi: Invalid frame count" --frames abc)
    kinetra_lab_add_argument_check(kinetra_reversi_arguments:seed-text kinetra_reversi
        "^Reversi: Invalid seed" --seed abc)
    kinetra_lab_add_argument_check(kinetra_reversi_arguments:opponent-unknown kinetra_reversi
        "^Reversi: Opponent must be random, greedy, minimax-2, alpha-beta-4, strategist or solver"
        --opponent grandmaster)
    kinetra_lab_add_argument_check(kinetra_reversi_arguments:color-unknown kinetra_reversi
        "^Reversi: Color must be black or white" --color red)
    kinetra_lab_add_argument_check(kinetra_reversi_arguments:unknown kinetra_reversi
        "^Reversi: Usage: kinetra_reversi" --scenario maze)
    kinetra_lab_add_smoke(reversi kinetra_reversi --seed 42)
    kinetra_lab_add_smoke(reversi-white kinetra_reversi --seed 42 --opponent greedy --color white)
endif()
