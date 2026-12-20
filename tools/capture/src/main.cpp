#include "capture/scenes/scenes.h"
#include "capture/stage.h"
#include "capture/stills.h"
#include "capture/tour/narration.h"
#include "capture/tour/tour.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/color_vision.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <stdlib.h>
#include <string>
#include <string_view>
#include <vector>

namespace {
struct FrameLimitReached {};

struct TourRequest {
    std::string target;
    std::string transcript;
    long frame_limit{};
    std::vector<std::string> parts;
};

TourRequest parse_tour_request(const std::vector<std::string> &arguments) {
    if (arguments.empty())
        throw std::invalid_argument("--tour needs a file or -");
    TourRequest request{arguments.front(), {}, 0, {}};
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        const auto &argument = arguments[i];
        if (argument != "--transcript" && argument != "--frames") {
            request.parts.push_back(argument);
            continue;
        }
        if (++i == arguments.size())
            throw std::invalid_argument(argument + " needs a value");
        if (argument == "--transcript") {
            request.transcript = arguments[i];
            continue;
        }
        std::size_t digits = 0;
        try {
            request.frame_limit = std::stol(arguments[i], &digits);
        } catch (const std::logic_error &) {
            digits = 0;
        }
        if (digits != arguments[i].size() || request.frame_limit <= 0)
            throw std::invalid_argument("The frame limit must be a positive number, not " + arguments[i]);
    }
    capture::require_tour_parts(request.parts);
    return request;
}

long write_tour(const TourRequest &request) {
    std::FILE *out = request.target == "-" ? stdout : std::fopen(request.target.c_str(), "wb");
    if (!out)
        throw std::runtime_error("Cannot write " + request.target);
    long frames = 0;
    try {
        kinetra::Runtime runtime("Kinetra tour", capture::tour_width, capture::tour_height);
        runtime.pacer().limit_frames(false);
        runtime.pacer().fix_frame_times(1.0 / capture::tour_frames_per_second);
        runtime.poll(false);
        capture::Tour tour(runtime, [&](const capture::Canvas &frame) {
            if (std::fwrite(frame.rgb.data(), 1, frame.rgb.size(), out) != frame.rgb.size())
                throw std::runtime_error("Could not write a tour frame; is the encoder still running?");
            if (++frames == request.frame_limit)
                throw FrameLimitReached{};
        });
        bool whole = request.parts.empty();
        try {
            capture::play_tour(tour, request.parts);
            // NOLINTNEXTLINE(bugprone-empty-catch)
        } catch (const FrameLimitReached &) {
            whole = false;
        }
        if (!request.transcript.empty()) {
            std::ofstream file(request.transcript);
            file << capture::to_json(whole ? tour.transcript() : tour.partial_transcript());
            if (!file)
                throw std::runtime_error("Cannot write " + request.transcript);
        }
    } catch (...) {
        if (out != stdout)
            std::fclose(out);
        throw;
    }
    if (out != stdout)
        std::fclose(out);
    return frames;
}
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
        std::cerr
            << "Usage: kinetra_capture [--color-vision <protan | deutan | tritan>] <output-directory> "
               "[scene...]\n"
               "       kinetra_capture --tour <file | -> [--transcript <file>] [--frames <n>] [part...]\n"
               "       kinetra_capture --tour-format\n"
               "       kinetra_capture --stills <output-directory> [still...]\nScenes:";
        for (const auto &scene : capture::scenes())
            std::cerr << ' ' << scene.name;
        std::cerr << "\nTour parts:";
        for (const auto part : capture::tour_parts())
            std::cerr << ' ' << part;
        std::cerr << '\n';
        return argc < 2 ? EXIT_FAILURE : EXIT_SUCCESS;
    }
    const std::string mode = argv[1];
    if (mode == "--tour-format") {
        std::cout << capture::tour_width << 'x' << capture::tour_height << ' '
                  << capture::tour_frames_per_second << '\n';
        return EXIT_SUCCESS;
    }
#ifndef _WIN32
    setenv("SDL_VIDEODRIVER", "offscreen", 0);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
    setenv("SDL_AUDIODRIVER", "dummy", 0);
#else
    if (!std::getenv("SDL_AUDIODRIVER"))
        _putenv_s("SDL_AUDIODRIVER", "dummy");
#endif
    try {
        if (mode == "--tour") {
            const long frames = write_tour(parse_tour_request({argv + 2, argv + argc}));
            std::cerr << "kinetra_capture: tour of " << frames << " frames, "
                      << frames / capture::tour_frames_per_second << " s\n";
            return EXIT_SUCCESS;
        }
        if (mode == "--stills") {
            if (argc < 3)
                throw std::invalid_argument("--stills needs an output directory");
            capture::write_stills(argv[2], std::vector<std::string>(argv + 3, argv + argc));
            return EXIT_SUCCESS;
        }
        if (mode == "--sketch") {
            const std::filesystem::path output = argv[2];
            std::filesystem::create_directories(output);
            const std::pair<const char *, std::pair<int, int>> sizes[] = {{"web", {1280, 800}},
                                                                          {"phone", {390, 844}}};
            for (const char *variant : {"a", "b", "c"})
                for (const auto &[size_name, size] : sizes) {
                    kinetra::Runtime runtime("Kinetra capture", size.first, size.second);
                    runtime.pacer().limit_frames(false);
                    runtime.pacer().fix_frame_times(capture::Stage::step_seconds);
                    runtime.poll(false);
                    capture::Stage stage(runtime, output,
                                         std::string("sketch-") + variant + "-" + size_name);
                    unsetenv("I4SIM_SKETCH");
                    stage.start_i4sim("3840x2400.json");
                    stage.press(kinetra::Key::space);
                    stage.wait(12);
                    stage.press(kinetra::Key::f);
                    stage.wait(0.5);
                    setenv("I4SIM_SKETCH", variant, 1);
                    stage.shot();
                }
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
