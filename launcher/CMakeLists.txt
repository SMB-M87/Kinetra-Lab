if(KINETRA_LAB_BUILD_RUNTIME)
    set(preview_dir "${CMAKE_CURRENT_SOURCE_DIR}/previews")
    set(preview_header "${CMAKE_CURRENT_BINARY_DIR}/still_files.h")
    file(GLOB preview_files CONFIGURE_DEPENDS "${preview_dir}/*.png")
    add_custom_command(OUTPUT "${preview_header}"
        COMMAND "${CMAKE_COMMAND}" "-Dinput_dir=${preview_dir}" "-Doutput=${preview_header}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/EmbedPreviews.cmake"
        DEPENDS EmbedPreviews.cmake ${preview_files}
        VERBATIM)
    add_library(kinetra_sessions src/applications.cpp src/alone.cpp src/attract.cpp src/gif.cpp src/my_data.cpp
        src/notice.cpp src/png_reader.cpp src/stills.cpp "${preview_header}")
    target_include_directories(kinetra_sessions PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_include_directories(kinetra_sessions PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    if(BUILD_TESTING)
        kinetra_add_doctest(kinetra_menu_tests PREFIX kinetra_menu
            SOURCES tests/menu_tests.cpp tests/attract_tests.cpp tests/png_reader_tests.cpp
            LIBRARIES kinetra_sessions kinetra_lab_testing Kinetra::TestArtifacts)
        kinetra_add_doctest(kinetra_gif_tests PREFIX kinetra_gif
            SOURCES tests/gif_tests.cpp LIBRARIES kinetra_sessions Kinetra::Film)
        kinetra_i4sim_bundle_blueprints(kinetra_gif_tests)
        kinetra_lab_label_long(kinetra_menu_tests kinetra_menu --test-suite=long)
        target_compile_definitions(kinetra_menu_tests PRIVATE KINETRA_LAB_PREVIEWS="${preview_dir}")
        kinetra_i4sim_bundle_blueprints(kinetra_menu_tests)
    endif()
    target_link_libraries(kinetra_sessions
        PUBLIC kinetra_demo_presentation kinetra_dotio_presentation kinetra_i4sim_presentation
            kinetra_evo_presentation kinetra_evo_school kinetra_reversi_presentation
            kinetra_skatepark_presentation Kinetra::Launcher
        PRIVATE Kinetra::Film)
    foreach(lab IN ITEMS kinetra_demo kinetra_dotio kinetra_i4sim kinetra_evo kinetra_reversi kinetra_skatepark)
        target_link_libraries(${lab} PRIVATE kinetra_sessions)
    endforeach()
    add_executable(kinetra src/main.cpp)
    target_link_libraries(kinetra PRIVATE kinetra_sessions)
    kinetra_i4sim_bundle_blueprints(kinetra)
    kinetra_executable_icon(kinetra)
    kinetra_web_executable(kinetra)
    if(EMSCRIPTEN)
        add_executable(kinetra_lab_web_scenes_check tests/web_scenes_check.cpp)
        target_link_libraries(kinetra_lab_web_scenes_check PRIVATE kinetra_sessions)
        kinetra_i4sim_bundle_blueprints(kinetra_lab_web_scenes_check)
        kinetra_web_executable(kinetra_lab_web_scenes_check)
    endif()
    kinetra_lab_add_smoke(launcher kinetra)
    kinetra_lab_add_smoke(launcher-demo kinetra --variant demo --agents 12 --seed 42)
    kinetra_lab_add_smoke(launcher-dotio kinetra --variant dotio --difficulty medium --seed 42)
    kinetra_lab_add_smoke(launcher-i4sim kinetra --variant i4sim --seed 42)
    kinetra_lab_add_smoke(launcher-evo kinetra --variant evo --seed 42)
    kinetra_lab_add_smoke(launcher-reversi kinetra --variant reversi --seed 42)
    kinetra_lab_add_smoke(launcher-skatepark kinetra --variant skatepark)
    kinetra_lab_add_smoke(launcher-reversi-choice kinetra --opponent strategist --color white --seed 42)
    kinetra_lab_add_smoke(launcher-scene-demo kinetra --scene
        "${CMAKE_CURRENT_SOURCE_DIR}/../labs/demo/tests/data/two-groups.json" --seed 42)
    kinetra_lab_add_smoke(launcher-dotio-legendary kinetra --variant dotio --difficulty legendary --seed 42)
    kinetra_lab_add_smoke(launcher-seed kinetra --variant dotio --seed 4294967295)
    if(TEST kinetra_smoke:launcher-seed)
        set_tests_properties(kinetra_smoke:launcher-seed PROPERTIES
            PASS_REGULAR_EXPRESSION "World seed: 4294967295\n.*120 frames")
    endif()
    foreach(case IN ITEMS "open-world:meadow" "ada-s-line:meadow" "settlers:meadow" "maze-with-hunters:maze"
            "rift-with-tools:rift")
        string(REPLACE ":" ";" parts "${case}")
        list(GET parts 0 name)
        list(GET parts 1 place)
        kinetra_lab_add_smoke(launcher-evo-${name} kinetra --habitat ${name} --seed 42)
        if(TEST kinetra_smoke:launcher-evo-${name})
            set_tests_properties(kinetra_smoke:launcher-evo-${name} PROPERTIES
                PASS_REGULAR_EXPRESSION "World seed: 42\nStart: ${place}\n.*120 frames")
        endif()
    endforeach()
    kinetra_lab_add_smoke(launcher-evo-start-rift kinetra --start rift --after 5 --seed 42)
    if(TEST kinetra_smoke:launcher-evo-start-rift)
        set_tests_properties(kinetra_smoke:launcher-evo-start-rift PROPERTIES
            PASS_REGULAR_EXPRESSION "World seed: 42\nStart: rift\n.*120 frames")
    endif()
    if(BUILD_TESTING AND KINETRA_TEST_GRAPHICS)
        add_test(NAME kinetra_smoke:launcher-data-memory COMMAND ${CMAKE_COMMAND}
            "-DLAUNCHER=$<TARGET_FILE:kinetra>" "-DHOME_DIR=${CMAKE_CURRENT_BINARY_DIR}/memory-smoke-home"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/memory_smoke.cmake")
        set_tests_properties(kinetra_smoke:launcher-data-memory PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
        add_test(NAME kinetra_smoke:launcher-restart COMMAND ${CMAKE_COMMAND}
            "-DLAUNCHER=$<TARGET_FILE:kinetra>" "-DDATA_DIR=${CMAKE_CURRENT_BINARY_DIR}/restart-smoke-data"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/restart_smoke.cmake")
        set_tests_properties(kinetra_smoke:launcher-restart PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
        add_test(NAME kinetra_smoke:launcher-variant-log COMMAND ${CMAKE_COMMAND}
            "-DLAUNCHER=$<TARGET_FILE:kinetra>" "-DLOG_DIR=${CMAKE_CURRENT_BINARY_DIR}/variant-log"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/variant_log.cmake")
        set_tests_properties(kinetra_smoke:launcher-variant-log PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
        kinetra_lab_add_non_ascii_folder(kinetra_smoke:launcher-data-non-ascii kinetra --data dotio/settings.json ON
            --variant dotio --difficulty hard --seed 42 --frames 30)
    endif()
    if(BUILD_TESTING)
        foreach(case IN ITEMS "negative:-1" "too-large:4294967296" "text:abc" "trailing:42x" "plus:+5")
            string(REPLACE ":" ";" parts "${case}")
            list(GET parts 0 name)
            list(GET parts 1 value)
            add_test(NAME kinetra_launcher:seed-${name} COMMAND $<TARGET_FILE:kinetra> --seed ${value})
            set_tests_properties(kinetra_launcher:seed-${name} PROPERTIES
                LABELS unit TIMEOUT 30 PASS_REGULAR_EXPRESSION "Kinetra: Invalid seed")
        endforeach()
        kinetra_lab_add_argument_check(kinetra_launcher:usage-names-scenarios kinetra
            "--scenario terrain[|]gravity[|].*[|]swarm[|]rally[]] [[]--habitat NAME" --unknown)
        kinetra_lab_add_argument_check(kinetra_launcher:frames-text kinetra
            "Kinetra: Argument outside supported range" --frames abc)
        kinetra_lab_add_argument_check(kinetra_launcher:agents-too-many kinetra
            "Kinetra: Argument outside supported range" --agents 301)
        kinetra_lab_add_argument_check(kinetra_launcher:habitat-unknown kinetra
            "Kinetra: Habitat must be one-line, maze, rift or river" --habitat lake)
        kinetra_lab_add_argument_check(kinetra_launcher:habitat-and-variant kinetra
            "Kinetra: --habitat is available for Evo" --variant dotio --habitat river)
        kinetra_lab_add_argument_check(kinetra_launcher:opponent-unknown kinetra
            "Kinetra: Opponent must be random, greedy, minimax-2, alpha-beta-4, strategist or solver"
            --opponent grandmaster)
        kinetra_lab_add_argument_check(kinetra_launcher:color-unknown kinetra
            "Kinetra: Color must be black or white" --color red)
        kinetra_lab_add_argument_check(kinetra_launcher:opponent-and-variant kinetra
            "Kinetra: --opponent and --color are available for Reversi" --variant dotio --opponent solver)
        kinetra_lab_add_argument_check(kinetra_launcher:color-and-habitat kinetra
            "Kinetra: --opponent and --color are available for Reversi" --habitat river --color white)
        foreach(value bad Demo dem demos)
            kinetra_lab_add_argument_check(kinetra_launcher:variant-unknown-${value} kinetra
                "Kinetra: Variant must be demo, dotio, i4sim, evo, reversi or skatepark" --variant ${value})
        endforeach()
        foreach(variant demo i4sim reversi skatepark)
            kinetra_lab_add_argument_check(kinetra_launcher:variant-${variant}-is-not-evo kinetra
                "Kinetra: --habitat is available for Evo" --variant ${variant} --habitat river)
        endforeach()
        kinetra_lab_add_argument_check(kinetra_launcher:variant-evo-takes-habitat kinetra
            "Kinetra: --scenario is available for Demo" --variant evo --habitat river --scenario terrain)
        kinetra_lab_add_argument_check(kinetra_launcher:start-unknown kinetra
            "Kinetra: Start must be meadow, maze, rift or river" --start lake)
        kinetra_lab_add_argument_check(kinetra_launcher:start-and-habitat kinetra
            "Kinetra: --start chooses a place of Evo's large world" --start maze --habitat river)
        kinetra_lab_add_argument_check(kinetra_launcher:start-and-variant kinetra
            "Kinetra: --start and --after are available for Evo" --variant dotio --start maze)
        kinetra_lab_add_argument_check(kinetra_launcher:after-and-scene kinetra
            "Kinetra: --start and --after are available for Evo" --after 60 --scene
            ${CMAKE_CURRENT_SOURCE_DIR}/../labs/demo/tests/data/two-groups.json)
        kinetra_lab_add_argument_check(kinetra_launcher:after-too-long kinetra
            "Kinetra: Argument outside supported range" --after 3601)
        kinetra_lab_add_argument_check(kinetra_launcher:after-zero kinetra
            "Kinetra: Argument outside supported range" --after 0)
        set(demo_scenes ${CMAKE_CURRENT_SOURCE_DIR}/../labs/demo/tests/data)
        set(dotio_balance ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/dotio-balance.json)
        kinetra_lab_add_argument_check(kinetra_launcher:scene-demo-broken kinetra
            "broken[.]json/data/radius: 0.05 is below 0.2" --scene ${demo_scenes}/broken.json)
        kinetra_lab_add_argument_check(kinetra_launcher:scene-dotio-balance kinetra
            "dotio-balance[.]json/format: is not demo[.]scene" --scene ${dotio_balance})
        kinetra_lab_add_argument_check(kinetra_launcher:scene-missing kinetra
            "absent[.]json: could not be read" --scene ${demo_scenes}/absent.json)
        kinetra_lab_add_argument_check(kinetra_launcher:scene-and-variant kinetra
            "Kinetra: --scene starts Demo's scene file" --variant dotio --scene ${demo_scenes}/two-groups.json)
        kinetra_lab_add_non_ascii_file(kinetra_launcher:scene-demo-non-ascii kinetra --scene
            ${demo_scenes}/broken.json 2 "broken[.]json/data/radius: 0.05 is below 0.2")
        foreach(case "demo-broken:${demo_scenes}/broken.json" "dotio-balance:${dotio_balance}"
                "missing:${demo_scenes}/absent.json")
            string(FIND "${case}" ":" colon)
            string(SUBSTRING "${case}" 0 ${colon} name)
            math(EXPR colon "${colon} + 1")
            string(SUBSTRING "${case}" ${colon} -1 scene)
            add_test(NAME kinetra_launcher:scene-${name}-exit COMMAND ${CMAKE_COMMAND}
                "-DPROGRAM=$<TARGET_FILE:kinetra>" "-DSCENE=${scene}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/../labs/demo/tests/scene_exit.cmake")
            set_tests_properties(kinetra_launcher:scene-${name}-exit PROPERTIES LABELS unit TIMEOUT 30)
        endforeach()
    endif()
    if(BUILD_TESTING AND KINETRA_TEST_GRAPHICS)
        find_package(SDL2 REQUIRED)
        find_package(OpenGL REQUIRED)
        kinetra_add_doctest(kinetra_runtime_tests PREFIX kinetra_graphics
            SOURCES tests/runtime_tests.cpp
            LIBRARIES kinetra_sessions kinetra_lab_testing SDL2::SDL2 OpenGL::GL LABELS graphics)
        kinetra_i4sim_bundle_blueprints(kinetra_runtime_tests)
    endif()
endif()

if(KINETRA_BUILD_RUNTIME)
    add_executable(kinetra_menu_sketches sketches/main.cpp ${CMAKE_SOURCE_DIR}/tools/capture/src/png.cpp)
    find_package(ZLIB REQUIRED)
    target_include_directories(kinetra_menu_sketches PRIVATE ${CMAKE_SOURCE_DIR}/tools/capture/include)
    target_link_libraries(kinetra_menu_sketches PRIVATE kinetra_sessions ZLIB::ZLIB)
endif()
