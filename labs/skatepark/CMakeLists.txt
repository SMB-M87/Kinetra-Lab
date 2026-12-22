add_library(kinetra_skatepark_logic src/park.cpp src/parts.cpp src/pieces.cpp
    src/reference_park.cpp src/rider.cpp)
target_compile_features(kinetra_skatepark_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_skatepark_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_skatepark_logic PUBLIC Kinetra::Simulation kinetra_lab)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_skatepark_tests PREFIX kinetra_skatepark
        SOURCES tests/control_tests.cpp tests/parts_tests.cpp tests/park_tests.cpp
            tests/pieces_tests.cpp tests/reference_park_tests.cpp tests/rider_tests.cpp
        LIBRARIES kinetra_skatepark_logic)
endif()
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_skatepark_presentation src/presentation/session.cpp src/presentation/top_view.cpp)
    target_link_libraries(kinetra_skatepark_presentation
        PUBLIC kinetra_skatepark_logic kinetra_lab Kinetra::Runtime)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    kinetra_add_doctest(kinetra_skatepark_presentation_tests PREFIX kinetra_skatepark_graphics
        SOURCES tests/presentation_tests.cpp LIBRARIES kinetra_skatepark_presentation
        LABELS graphics)
endif()
add_executable(kinetra_skatepark src/main.cpp)
target_link_libraries(kinetra_skatepark PRIVATE kinetra_skatepark_logic kinetra_lab_storage)
kinetra_executable_icon(kinetra_skatepark)
if(KINETRA_BUILD_RUNTIME)
    target_compile_definitions(kinetra_skatepark PRIVATE SKATEPARK_RUNTIME)
    target_link_libraries(kinetra_skatepark PRIVATE kinetra_skatepark_presentation)
endif()
kinetra_lab_add_smoke(skatepark kinetra_skatepark)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:frames-text kinetra_skatepark
    "^Invalid frame count" --frames abc)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:unknown kinetra_skatepark
    "^Usage: kinetra_skatepark" --unknown)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:parts-frames kinetra_skatepark
    "^--parts prints without a window" --parts --frames 3)
kinetra_lab_add_argument_check(kinetra_skatepark_arguments:parts kinetra_skatepark
    "bowl: concrete.*Parts: 30" --parts)
