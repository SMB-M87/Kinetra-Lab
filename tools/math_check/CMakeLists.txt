# The unit tests of check_math.py, which also run the check on this tree, as one CTest case.
# They need Python 3 and run on Linux, where CI runs the check; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_math_check
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_math_check PROPERTIES LABELS unit TIMEOUT 120)
endif()
