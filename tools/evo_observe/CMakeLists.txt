# The unit tests of observe_seeds.py, experiments.py and distill.py, against a stand-in for kinetra_evo,
# as one CTest case.
# They need Python 3 and run on Linux; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_evo_observe_seeds
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_evo_observe_seeds PROPERTIES LABELS unit TIMEOUT 120)
endif()
