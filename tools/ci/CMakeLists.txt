# The unit tests of windows_watch.py, of the prune-branches workflow and of the Pages
# publication (one deploy per merge) as one CTest case
# (tools/ci/README.md). They need Python 3 and run on Linux, where the After CI workflow runs
# the script; the Windows builds skip them.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND NOT WIN32)
    add_test(NAME kinetra_ci_windows_watch
        COMMAND ${Python3_EXECUTABLE} -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set_tests_properties(kinetra_ci_windows_watch PROPERTIES LABELS unit TIMEOUT 60)
endif()
