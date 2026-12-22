add_library(kinetra_reversi_logic
    src/board.cpp src/evaluation.cpp src/game.cpp src/opponents.cpp src/search.cpp)
target_compile_features(kinetra_reversi_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_reversi_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_reversi_logic PUBLIC Kinetra::Simulation kinetra_lab)
if(BUILD_TESTING)
    add_library(kinetra_reversi_testing INTERFACE)
    target_include_directories(kinetra_reversi_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/include)
    target_link_libraries(kinetra_reversi_testing INTERFACE kinetra_reversi_logic)
    kinetra_add_doctest(kinetra_reversi_tests PREFIX kinetra_reversi
        SOURCES tests/answer_tests.cpp tests/board_tests.cpp tests/evaluation_tests.cpp tests/game_tests.cpp
            tests/opponents_tests.cpp tests/othello_tests.cpp LIBRARIES kinetra_reversi_testing)
    kinetra_add_doctest(kinetra_reversi_perft_tests PREFIX kinetra_reversi_perft
        SOURCES tests/perft_tests.cpp LIBRARIES kinetra_reversi_testing LABELS slow TIMEOUT 600)
    kinetra_add_doctest(kinetra_reversi_ladder_tests PREFIX kinetra_reversi_ladder
        SOURCES tests/ladder_tests.cpp LIBRARIES kinetra_reversi_testing LABELS soak TIMEOUT 900)
endif()
