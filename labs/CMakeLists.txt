find_package(nlohmann_json 3.11 REQUIRED)
find_package(Threads REQUIRED)

if(BUILD_TESTING)
    add_library(kinetra_lab_testing INTERFACE)
    target_include_directories(kinetra_lab_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared/tests/include)
    target_link_libraries(kinetra_lab_testing INTERFACE Kinetra::Simulation)
    target_compile_features(kinetra_lab_testing INTERFACE cxx_std_20)
endif()
add_library(kinetra_lab INTERFACE)
target_include_directories(kinetra_lab INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared/include)
target_link_libraries(kinetra_lab INTERFACE Kinetra::Simulation)
target_compile_features(kinetra_lab INTERFACE cxx_std_20)
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_lab_tests PREFIX kinetra_lab
        SOURCES shared/tests/shared_tests.cpp shared/tests/side_by_side_tests.cpp LIBRARIES kinetra_lab
            nlohmann_json::nlohmann_json)
    kinetra_add_doctest(kinetra_lab_control_tests PREFIX kinetra_lab_control
        SOURCES shared/tests/control_tests.cpp LIBRARIES kinetra_lab Kinetra::Control Threads::Threads)
    kinetra_add_doctest(kinetra_lab_record_tests PREFIX kinetra_lab_record
        SOURCES shared/tests/record_tests.cpp LIBRARIES kinetra_lab Kinetra::Control)
endif()
find_package(Python3 COMPONENTS Interpreter)
set(kinetra_lab_control_session_script ${CMAKE_CURRENT_SOURCE_DIR}/shared/tests/control_session.py)
set(kinetra_lab_record_session_script ${CMAKE_CURRENT_SOURCE_DIR}/shared/tests/record_session.py)
function(kinetra_lab_add_record_session name target)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "SESSION;PART;WHOLE" "")
    set(session)
    if(arg_SESSION)
        set(session --session "${arg_SESSION}" --ticks ${arg_PART} ${arg_WHOLE})
    endif()
    if(BUILD_TESTING AND Python3_Interpreter_FOUND AND NOT WIN32 AND NOT EMSCRIPTEN)
        add_test(NAME ${name} COMMAND ${Python3_EXECUTABLE} -B ${kinetra_lab_record_session_script} ${session}
            ${CMAKE_CURRENT_BINARY_DIR}/${name}.run $<TARGET_FILE:${target}> ${arg_UNPARSED_ARGUMENTS}
            WORKING_DIRECTORY ${KinetraLab_SOURCE_DIR})
        set_tests_properties(${name} PROPERTIES LABELS unit TIMEOUT 120)
    endif()
endfunction()
function(kinetra_lab_add_replay name target record tick)
    if(BUILD_TESTING)
        add_test(NAME ${name} COMMAND $<TARGET_FILE:${target}> --replay ${record} --to ${tick}
            WORKING_DIRECTORY ${KinetraLab_SOURCE_DIR})
        set_tests_properties(${name} PROPERTIES LABELS unit TIMEOUT 120)
    endif()
endfunction()
function(kinetra_lab_add_control_session name target)
    if(BUILD_TESTING AND Python3_Interpreter_FOUND AND NOT WIN32 AND NOT EMSCRIPTEN)
        add_test(NAME ${name} COMMAND ${Python3_EXECUTABLE} -B
            ${kinetra_lab_control_session_script} $<TARGET_FILE:${target}> ${ARGN})
        set_tests_properties(${name} PROPERTIES LABELS unit TIMEOUT 90)
    endif()
endfunction()
add_library(kinetra_lab_storage STATIC shared/src/storage.cpp shared/src/storage_web.cpp
    shared/src/scene_file.cpp shared/src/saved_settings.cpp shared/src/run_log.cpp)
target_link_libraries(kinetra_lab_storage PUBLIC kinetra_lab nlohmann_json::nlohmann_json)
if(WIN32)
    target_link_libraries(kinetra_lab_storage PRIVATE shell32)
endif()
if(BUILD_TESTING)
    kinetra_add_doctest(kinetra_lab_storage_tests PREFIX kinetra_lab_storage
        SOURCES shared/tests/storage_tests.cpp LIBRARIES kinetra_lab_storage kinetra_lab_testing Threads::Threads)
    kinetra_add_doctest(kinetra_lab_saved_settings_tests PREFIX kinetra_lab_saved_settings
        SOURCES shared/tests/saved_settings_tests.cpp LIBRARIES kinetra_lab_storage)
    kinetra_add_doctest(kinetra_lab_scene_file_tests PREFIX kinetra_lab_scene_file
        SOURCES shared/tests/scene_file_tests.cpp LIBRARIES kinetra_lab_storage)
    kinetra_add_doctest(kinetra_lab_run_log_tests PREFIX kinetra_lab_run_log
        SOURCES shared/tests/run_log_tests.cpp LIBRARIES kinetra_lab_storage Kinetra::TestArtifacts)
endif()
if(EMSCRIPTEN)
    add_executable(kinetra_lab_web_store_check shared/tests/web_store_check.cpp)
    target_link_libraries(kinetra_lab_web_store_check PRIVATE kinetra_lab_storage)
    kinetra_web_executable(kinetra_lab_web_store_check)
endif()
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_lab_guide_tests PREFIX kinetra_lab_guide
        SOURCES shared/tests/guide_tests.cpp LIBRARIES kinetra_lab_storage Kinetra::Runtime)
    kinetra_add_doctest(kinetra_lab_explain_session_tests PREFIX kinetra_lab_explain_session
        SOURCES shared/tests/explain_session_tests.cpp LIBRARIES kinetra_lab_testing kinetra_lab Kinetra::Runtime)
    kinetra_add_doctest(kinetra_lab_file_picker_tests PREFIX kinetra_lab_file_picker
        SOURCES shared/tests/file_picker_tests.cpp LIBRARIES kinetra_lab_storage kinetra_lab_testing Kinetra::Runtime)
    if(KINETRA_TEST_GRAPHICS)
        kinetra_add_doctest(kinetra_lab_guide_graphics_tests PREFIX kinetra_lab_guide_graphics
            SOURCES shared/tests/guide_graphics_tests.cpp LIBRARIES kinetra_lab_storage Kinetra::Runtime
            LABELS graphics)
    endif()
endif()
add_subdirectory(demo)
add_subdirectory(dotio)
add_subdirectory(i4sim)
add_subdirectory(reversi)
add_subdirectory(skatepark)
if(BUILD_TESTING AND KINETRA_BUILD_RUNTIME)
    kinetra_add_doctest(kinetra_lab_palette_tests PREFIX kinetra_lab_palette
        SOURCES shared/tests/palette_tests.cpp LIBRARIES kinetra_demo_presentation kinetra_dotio_presentation
            kinetra_i4sim_presentation kinetra_evo_presentation kinetra_reversi_presentation)
endif()
add_subdirectory(evo)
