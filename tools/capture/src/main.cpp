#include "capture/scenes/scenes.h"
#include "capture/stage.h"
#include "capture/stills.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/color_vision.h>

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <stdlib.h>
#include <string>
#include <string_view>
#include <vector>

namespace {
kinetra::ColorVision parse_color_vision(std::string_view name) {
    for (const auto vision : kinetra::color_visions)
        if (vision != kinetra::ColorVision::normal && kinetra::vision_name(vision) == name)
            return vision;
    throw std::invalid_argument("--color-vision takes protan, deutan or tritan, not '" + std::string(name) +
                                "'");
}
}

int main(int argc, char **argv) {
    if (argc < 2 || std::string(argv[1]) == "--help") {
        std::cerr << "Usage: kinetra_capture [--color-vision <protan | deutan | tritan>] <output-directory> "
                     "[scene...]\n"
                     "       kinetra_capture --stills <output-directory> [still...]\nScenes:";
        for (const auto &scene : capture::scenes())
            std::cerr << ' ' << scene.name;
        std::cerr << '\n';
        return argc < 2 ? EXIT_FAILURE : EXIT_SUCCESS;
    }
    const std::string mode = argv[1];
#ifndef _WIN32
    setenv("SDL_VIDEODRIVER", "offscreen", 0);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
    setenv("SDL_AUDIODRIVER", "dummy", 0);
#else
    if (!std::getenv("SDL_AUDIODRIVER"))
        _putenv_s("SDL_AUDIODRIVER", "dummy");
#endif
    try {
        if (mode == "--stills") {
            if (argc < 3)
                throw std::invalid_argument("--stills needs an output directory");
            capture::write_stills(argv[2], std::vector<std::string>(argv + 3, argv + argc));
            return EXIT_SUCCESS;
        }
        int first = 1;
        auto vision = kinetra::ColorVision::normal;
        if (mode == "--color-vision") {
            vision = parse_color_vision(argc > 2 ? argv[2] : "");
            first = 3;
            if (argc < 4)
                throw std::invalid_argument("--color-vision needs an output directory after the vision");
        }
        const std::string directory_argument = argv[first];
        if (directory_argument.starts_with("--"))
            throw std::invalid_argument("Unknown option " + directory_argument + "; see --help");
        const std::filesystem::path output = directory_argument;
        const std::vector<std::string> names(argv + first + 1, argv + argc);
        const auto selected = capture::select_scenes(names);
        std::filesystem::create_directories(output);
        for (const auto *scene : selected) {
            kinetra::Runtime runtime("Kinetra capture", scene->width, scene->height);
            runtime.pacer().limit_frames(false);
            runtime.pacer().fix_frame_times(capture::Stage::step_seconds);
            runtime.poll(false);
            const auto directory = output / capture::output_subdirectory(scene->gallery);
            std::filesystem::create_directories(directory);
            capture::Stage stage(runtime, directory, std::string(scene->name));
            stage.set_color_vision(vision);
            scene->script(stage);
            std::cout << (capture::output_subdirectory(scene->gallery) / scene->name).string()
                      << (scene->kind == capture::SceneKind::clip ? "/" : ".png") << '\n';
        }
    } catch (const std::exception &error) {
        std::cerr << "kinetra_capture: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
