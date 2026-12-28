include_guard(GLOBAL)

set(KINETRA_LAB_LABEL_LONG_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/LabelLongTests.cmake")

function(kinetra_lab_label_long executable prefix)
    set(tests_file "${CMAKE_CURRENT_BINARY_DIR}/${executable}_long_tests.cmake")
    set(include_file "${CMAKE_CURRENT_BINARY_DIR}/${executable}_long.cmake")
    get_property(executor TARGET ${executable} PROPERTY CROSSCOMPILING_EMULATOR)
    add_custom_command(TARGET ${executable} POST_BUILD
        BYPRODUCTS "${tests_file}"
        COMMAND "${CMAKE_COMMAND}"
            -D "TEST_EXECUTABLE=$<TARGET_FILE:${executable}>"
            -D "TEST_EXECUTOR=${executor}"
            -D "TEST_PREFIX=${prefix}"
            -D "TEST_FILTER=${ARGN}"
            -D "OUTPUT=${tests_file}"
            -P "${KINETRA_LAB_LABEL_LONG_SCRIPT}"
        VERBATIM)
    set_property(TARGET ${executable} APPEND PROPERTY LINK_DEPENDS "${KINETRA_LAB_LABEL_LONG_SCRIPT}")
    file(WRITE "${include_file}" "include(\"${tests_file}\" OPTIONAL)\n")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${include_file}")
endfunction()

function(kinetra_lab_start_first test)
    string(MD5 id "${test}")
    set(include_file "${CMAKE_CURRENT_BINARY_DIR}/first_${id}.cmake")
    file(WRITE "${include_file}" "set_tests_properties([==[${test}]==] PROPERTIES COST 3000)\n")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${include_file}")
endfunction()
