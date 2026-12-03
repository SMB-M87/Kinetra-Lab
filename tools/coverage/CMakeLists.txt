# The unit tests of coverage_report.py as one CTest case. They need Python 3 and run on Linux,
# where CI writes the report; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_coverage_report
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_coverage_report PROPERTIES LABELS unit TIMEOUT 60)
endif()
