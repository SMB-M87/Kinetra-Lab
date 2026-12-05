# Evo: the Evolution lab (#263). Creatures with a small neural network go to school with the
# other labs' AI and then evolve in a meadow of their own.
add_library(kinetra_evo_logic src/brain.cpp src/lessons.cpp src/senses.cpp src/world.cpp)
target_compile_features(kinetra_evo_logic PUBLIC cxx_std_20)
target_include_directories(kinetra_evo_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kinetra_evo_logic PUBLIC Kinetra::Simulation)
# The school watches other labs through their headless logic libraries. It is the one place
# where this lab includes another application's headers, kept apart from kinetra_evo_logic
# and private to this target, so the creatures themselves depend on Kinetra only.
add_library(kinetra_evo_school src/school/demo_teacher.cpp)
target_link_libraries(kinetra_evo_school PUBLIC kinetra_evo_logic PRIVATE kinetra_demo_logic)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_evo_tests PREFIX kinetra_evo
        SOURCES tests/brain_tests.cpp tests/school_tests.cpp tests/world_tests.cpp
        LIBRARIES kinetra_evo_school kinetra_lab_testing)
endif()
# Headless: schools the founders, runs a meadow and prints its census.
add_executable(kinetra_evo src/main.cpp)
target_link_libraries(kinetra_evo PRIVATE kinetra_evo_school kinetra_lab)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seed-text kinetra_evo "^Invalid seed" --seed abc)
kinetra_lab_add_argument_check(kinetra_evo_arguments:seconds-zero kinetra_evo "^Invalid seconds" --seconds 0)
