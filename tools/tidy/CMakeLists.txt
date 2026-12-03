# The unit tests of tidy_changed.py as one CTest case. They need Python 3 and Git and run on
# Linux, where CI runs the tool; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_tidy_changed
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_tidy_changed PROPERTIES LABELS unit TIMEOUT 120)
endif()
