# The unit tests of build_page.py as one CTest case. They need Python 3 and git and run on
# Linux, where the Site workflow builds the page; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_progress_page
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_progress_page PROPERTIES LABELS unit TIMEOUT 60)
endif()
