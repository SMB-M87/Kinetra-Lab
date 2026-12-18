if(KINETRA_LAB_BUILD_RUNTIME)
    # The cards' stills (previews/*.png, tools/capture/capture_stills.sh), embedded as bytes.
    set(preview_dir "${CMAKE_CURRENT_SOURCE_DIR}/previews")
    set(preview_header "${CMAKE_CURRENT_BINARY_DIR}/still_files.h")
    file(GLOB preview_files CONFIGURE_DEPENDS "${preview_dir}/*.png")
    add_custom_command(OUTPUT "${preview_header}"
        COMMAND "${CMAKE_COMMAND}" "-Dinput_dir=${preview_dir}" "-Doutput=${preview_header}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/EmbedPreviews.cmake"
        DEPENDS EmbedPreviews.cmake ${preview_files}
        VERBATIM)
    add_library(kinetra_sessions src/applications.cpp src/alone.cpp src/my_data.cpp src/notice.cpp src/school_wait.cpp
        src/png_reader.cpp src/stills.cpp "${preview_header}")
    target_include_directories(kinetra_sessions PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_include_directories(kinetra_sessions PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    if(BUILD_TESTING)
        # Window-free: builds the registrations but never creates a session. It reads the
        # committed stills, and i4sim's catalog beside it gives i4sim's page its cards.
        kinetra_add_doctest(kinetra_menu_tests PREFIX kinetra_menu
            SOURCES tests/menu_tests.cpp tests/png_reader_tests.cpp LIBRARIES kinetra_sessions Kinetra::TestArtifacts)
        target_compile_definitions(kinetra_menu_tests PRIVATE KINETRA_LAB_PREVIEWS="${preview_dir}")
        kinetra_i4sim_bundle_blueprints(kinetra_menu_tests)
    endif()
    target_link_libraries(kinetra_sessions
        PUBLIC kinetra_demo_presentation kinetra_dotio_presentation kinetra_i4sim_presentation
            kinetra_evo_presentation kinetra_evo_school Kinetra::Launcher)
    # Each lab's direct executable runs its lab alone in the launcher's loop (launcher/alone.h),
    # so the first button of its settings panel opens its own menu instead of ending the program.
    # Linked here because labs/ is added before launcher/.
    foreach(lab IN ITEMS kinetra_demo kinetra_dotio kinetra_i4sim kinetra_evo)
        target_link_libraries(${lab} PRIVATE kinetra_sessions)
    endforeach()
    add_executable(kinetra src/main.cpp)
    target_link_libraries(kinetra PRIVATE kinetra_sessions)
    kinetra_i4sim_bundle_blueprints(kinetra)
    kinetra_executable_icon(kinetra)
    # On the web, kinetra.html with kinetra.js and kinetra.wasm (Kinetra's cmake/KinetraWeb.cmake);
    # elsewhere nothing.
    kinetra_web_executable(kinetra)
    # The web build's page of the scenes check (tools/web/web_store.mjs, #919): a scene that MY
    # DATA's IMPORT took in is listed under MY SCENES after a reload, and runs. Built by the `web`
    # preset, not packaged.
    if(EMSCRIPTEN)
        add_executable(kinetra_lab_web_scenes_check tests/web_scenes_check.cpp)
        target_link_libraries(kinetra_lab_web_scenes_check PRIVATE kinetra_sessions)
        kinetra_i4sim_bundle_blueprints(kinetra_lab_web_scenes_check)
        kinetra_web_executable(kinetra_lab_web_scenes_check)
    endif()
    kinetra_lab_add_smoke(launcher kinetra)
    # A fixed seed, as for kinetra_dotio and kinetra_i4sim, so a failure replays.
    kinetra_lab_add_smoke(launcher-demo kinetra --variant demo --agents 12 --seed 42)
    kinetra_lab_add_smoke(launcher-dotio kinetra --variant dotio --difficulty medium --seed 42)
    kinetra_lab_add_smoke(launcher-i4sim kinetra --variant i4sim --seed 42)
    # Evo opens on Ada's line, founded by a compiled-in graduate without a school (#1032).
    kinetra_lab_add_smoke(launcher-evo kinetra --variant evo --seed 42)
    # The meadow's founders go to school first (AT SCHOOL), which a Release build does in about
    # two seconds.
    kinetra_lab_add_smoke(launcher-evo-school kinetra --habitat meadow --seed 42)
    # Demo's scene file, started by the launcher (#502).
    kinetra_lab_add_smoke(launcher-scene-demo kinetra --scene
        "${CMAKE_CURRENT_SOURCE_DIR}/../labs/demo/tests/data/two-groups.json" --seed 42)
    # Dotio's fourth difficulty (#941).
    kinetra_lab_add_smoke(launcher-dotio-legendary kinetra --variant dotio --difficulty legendary --seed 42)
    # A given --seed is the world seed of the run: printed, then 120 frames drawn.
    kinetra_lab_add_smoke(launcher-seed kinetra --variant dotio --seed 4294967295)
    if(TEST kinetra_smoke:launcher-seed)
        set_tests_properties(kinetra_smoke:launcher-seed PROPERTIES
            PASS_REGULAR_EXPRESSION "World seed: 4294967295\n.*120 frames")
    endif()
    # A run with --data memory writes nothing into a person's data folder: under a fresh home
    # folder, which holds the data folder of every platform, it makes none.
    if(BUILD_TESTING AND KINETRA_TEST_GRAPHICS)
        add_test(NAME kinetra_smoke:launcher-data-memory COMMAND ${CMAKE_COMMAND}
            "-DLAUNCHER=$<TARGET_FILE:kinetra>" "-DHOME_DIR=${CMAKE_CURRENT_BINARY_DIR}/memory-smoke-home"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/memory_smoke.cmake")
        set_tests_properties(kinetra_smoke:launcher-data-memory PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
        # Two runs over one data folder: Dotio's last difficulty outlives the first (#475).
        add_test(NAME kinetra_smoke:launcher-restart COMMAND ${CMAKE_COMMAND}
            "-DLAUNCHER=$<TARGET_FILE:kinetra>" "-DDATA_DIR=${CMAKE_CURRENT_BINARY_DIR}/restart-smoke-data"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/restart_smoke.cmake")
        set_tests_properties(kinetra_smoke:launcher-restart PROPERTIES LABELS "graphics;unit" TIMEOUT 120)
        # A data folder named outside ASCII gets Dotio's last difficulty (#925).
        kinetra_lab_add_non_ascii_folder(kinetra_smoke:launcher-data-non-ascii kinetra --data dotio/settings.json ON
            --variant dotio --difficulty hard --seed 42 --frames 30)
    endif()
    if(BUILD_TESTING)
        # Window-free: a seed outside 0..4294967295 stops kinetra before it opens a window.
        foreach(case IN ITEMS "negative:-1" "too-large:4294967296" "text:abc" "trailing:42x" "plus:+5")
            string(REPLACE ":" ";" parts "${case}")
            list(GET parts 0 name)
            list(GET parts 1 value)
            add_test(NAME kinetra_launcher:seed-${name} COMMAND $<TARGET_FILE:kinetra> --seed ${value})
            set_tests_properties(kinetra_launcher:seed-${name} PROPERTIES
                LABELS unit TIMEOUT 30 PASS_REGULAR_EXPRESSION "Kinetra: Invalid seed")
        endforeach()
        # The same for --frames and --agents: a text that is no number gets the launcher's words.
        kinetra_lab_add_argument_check(kinetra_launcher:frames-text kinetra
            "Kinetra: Argument outside supported range" --frames abc)
        kinetra_lab_add_argument_check(kinetra_launcher:agents-too-many kinetra
            "Kinetra: Argument outside supported range" --agents 301)
        # --habitat names one of Evo's worlds and starts Evo; another name lists them all.
        kinetra_lab_add_argument_check(kinetra_launcher:habitat-unknown kinetra
            "Kinetra: Habitat must be meadow, .* or ada-s-line" --habitat lake)
        kinetra_lab_add_argument_check(kinetra_launcher:habitat-and-variant kinetra
            "Kinetra: --habitat is available for Evo" --variant dotio --habitat meadow)
        # Demo's scene file (--scene, #502); a broken one prints every problem and exits with 2
        # before a window, as kinetra_demo does. Dotio has no scene files (#941): its old balance
        # file is a file of another format.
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
        # A scene file in a folder named outside ASCII is read, not missing (#925).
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
            SOURCES tests/runtime_tests.cpp LIBRARIES kinetra_sessions SDL2::SDL2 OpenGL::GL LABELS graphics)
        kinetra_i4sim_bundle_blueprints(kinetra_runtime_tests)
    endif()
endif()
