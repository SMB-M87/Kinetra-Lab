# Evo: the Evolution lab (#263). Creatures with a small neural network go to school with the
# other labs' AI and then evolve in a meadow of their own.
add_library(kinetra_evo_logic src/application.cpp src/brain.cpp src/lessons.cpp src/senses.cpp src/world.cpp)
target_compile_features(kinetra_evo_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_evo_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# kinetra_lab/debug.h is headless: the menu rows that every Lab application shares.
target_link_libraries(kinetra_evo_logic PUBLIC Kinetra::Simulation kinetra_lab)
# The school watches other labs through their headless logic libraries. It is the one place
# where this lab includes another application's headers, kept apart from kinetra_evo_logic
# and private to this target, so the creatures themselves depend on Kinetra only.
add_library(kinetra_evo_school src/school/demo_teacher.cpp)
target_link_libraries(kinetra_evo_school PUBLIC kinetra_evo_logic PRIVATE kinetra_demo_logic)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_evo_tests PREFIX kinetra_evo
        SOURCES tests/application_tests.cpp tests/brain_tests.cpp tests/school_tests.cpp tests/world_tests.cpp
        LIBRARIES kinetra_evo_school kinetra_lab_testing)
endif()
# Schools the founders and shows their meadow in a window, or runs it without one
# (--seconds) and prints its census; without the runtime only the latter.
add_executable(kinetra_evo src/main.cpp)
target_link_libraries(kinetra_evo PRIVATE kinetra_evo_school kinetra_lab)
kinetra_executable_icon(kinetra_evo)
if(KINETRA_BUILD_RUNTIME)
    add_library(kinetra_evo_presentation src/presentation/presentation.cpp src/presentation/session.cpp)
    target_link_libraries(kinetra_evo_presentation PUBLIC kinetra_evo_logic kinetra_lab Kinetra::Runtime)
    target_compile_definitions(kinetra_evo PRIVATE EVO_RUNTIME)
    target_link_libraries(kinetra_evo PRIVATE kinetra_evo_presentation)
    # Without a school, so the smoke run does not wait for Demo's showcases.
    kinetra_lab_add_smoke(evo kinetra_evo --unschooled)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME AND KINETRA_TEST_GRAPHICS)
    kinetra_add_doctest(kinetra_evo_presentation_tests PREFIX kinetra_evo_graphics
        SOURCES tests/presentation_tests.cpp LIBRARIES kinetra_evo_presentation
        LABELS graphics)
endif()
kinetra_lab_add_argument_check(kinetra_evo_arguments:seed-text kinetra_evo "^Invalid seed" --seed abc)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seconds-zero kinetra_evo "^Invalid seconds" --seconds 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:frames-zero kinetra_evo "^Invalid frame count" --frames 0)
kinetra_lab_add_argument_check(kinetra_evo_arguments:frames-and-seconds kinetra_evo
    "^--frames is for the window" --frames 5 --seconds 5)
