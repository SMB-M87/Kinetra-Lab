include_guard(GLOBAL)

function(kinetra_lab_label_long executable prefix)
    set(tests_file "${CMAKE_CURRENT_BINARY_DIR}/${executable}_long_tests.cmake")
    set(include_file "${CMAKE_CURRENT_BINARY_DIR}/${executable}_long.cmake")
    set(script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/LabelLongTests.cmake")
    get_property(executor TARGET ${executable} PROPERTY CROSSCOMPILING_EMULATOR)
    add_custom_command(TARGET ${executable} POST_BUILD
        BYPRODUCTS "${tests_file}"
        COMMAND "${CMAKE_COMMAND}"
            -D "TEST_EXECUTABLE=$<TARGET_FILE:${executable}>"
            -D "TEST_EXECUTOR=${executor}"
            -D "TEST_PREFIX=${prefix}"
            -D "TEST_FILTER=${ARGN}"
            -D "OUTPUT=${tests_file}"
            -P "${script}"
        VERBATIM)
    set_property(TARGET ${executable} APPEND PROPERTY LINK_DEPENDS "${script}")
    file(WRITE "${include_file}" "include(\"${tests_file}\" OPTIONAL)\n")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${include_file}")
endfunction()
