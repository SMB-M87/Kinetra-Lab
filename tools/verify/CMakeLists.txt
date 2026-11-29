# The unit tests of verify_impact.py and of its table, as one CTest case. They need Python 3
# and run on Linux, where the tool runs; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_verify_impact
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_verify_impact PROPERTIES
        LABELS unit
        TIMEOUT 120
        ENVIRONMENT "KINETRA_VERIFY_BUILD_DIR=${CMAKE_BINARY_DIR};KINETRA_VERIFY_CTEST=${CMAKE_CTEST_COMMAND}")
endif()
