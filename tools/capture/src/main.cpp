// kinetra_capture: renders the screenshots and clip frames of docs/media. See README.md.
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
/// Ends a tour that was asked for a limited number of frames.
struct FrameLimitReached {};

/// What `--tour` was asked for.
struct TourRequest {
    /// The file the frames go to, or "-" for standard output.
    std::string target;
    /// The file the chapters and spoken lines go to as JSON; empty for none.
    std::string transcript;
    /// Stop after this many frames; 0 plays the tour to its end.
    long frame_limit{};
    /// The parts to play, in the tour's order; empty for all of them.
    std::vector<std::string> parts;
};

/// The request in the arguments after `--tour`. Throws std::invalid_argument for a missing
/// target or value, for a frame limit that is not a positive number, and for a part the tour
/// does not have: before a window opens or the target is written.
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

/// Plays the tour and writes its frames as raw RGB, eight bits per channel, rows top-down,
/// to the request's target, and its chapters and spoken lines to the request's transcript file. A
/// whole tour has to make a chapter list (capture::Narration::finish()); a tour of some parts
/// or of limited frames writes what it has. Returns the number of frames played.
long write_tour(const TourRequest &request) {
    std::FILE *out = request.target == "-" ? stdout : std::fopen(request.target.c_str(), "wb");
    if (!out)
        throw std::runtime_error("Cannot write " + request.target);
    long frames = 0;
    try {
        kinetra::Runtime runtime("Kinetra tour", capture::tour_width, capture::tour_height);
        // Frames go to an encoder, not to a viewer: nothing has to wait for a display, and
        // each frame stands for one refresh of the video's 60 Hz.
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
            // NOLINTNEXTLINE(bugprone-empty-catch): the requested end of the tour, not an error.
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
/// The deficiency `name` names for --color-vision. Throws std::invalid_argument for
/// another name, normal vision included, which needs no option.
kinetra::ColorVision parse_color_vision(std::string_view name) {
    for (const auto vision : kinetra::color_visions)
        if (vision != kinetra::ColorVision::normal && kinetra::vision_name(vision) == name)
            return vision;
    throw std::invalid_argument("--color-vision takes protan, deutan or tritan, not '" + std::string(name) +
                                "'");
}
} // namespace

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
        // What an encoder has to be told about the raw frames of --tour.
        std::cout << capture::tour_width << 'x' << capture::tour_height << ' '
                  << capture::tour_frames_per_second << '\n';
        return EXIT_SUCCESS;
    }
#ifndef _WIN32
    // Offscreen software rendering, unless the caller chose otherwise: no window opens, and
    // software Mesa gives the same pixels on every machine.
    setenv("SDL_VIDEODRIVER", "offscreen", 0);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
    // SDL's silent audio driver: a capture plays no sound, on a machine with speakers too
    // (labs/README.md, "Sound").
    setenv("SDL_AUDIODRIVER", "dummy", 0);
#else
    if (!std::getenv("SDL_AUDIODRIVER"))
        _putenv_s("SDL_AUDIODRIVER", "dummy");
#endif
    try {
        if (mode == "--tour") {
            const long frames = write_tour(parse_tour_request({argv + 2, argv + argc}));
            // Standard output may carry the frames, so the report goes to standard error.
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
        // --color-vision writes every picture as that deficiency sees it.
        int first = 1;
        auto vision = kinetra::ColorVision::normal;
        if (mode == "--color-vision") {
            vision = parse_color_vision(argc > 2 ? argv[2] : "");
            first = 3;
            if (argc < 4)
                throw std::invalid_argument("--color-vision needs an output directory after the vision");
        }
        const std::string directory_argument = argv[first];
        // An option this tool does not know, such as the removed --tour-check, is no directory.
        if (directory_argument.starts_with("--"))
            throw std::invalid_argument("Unknown option " + directory_argument + "; see --help");
        const std::filesystem::path output = directory_argument;
        const std::vector<std::string> names(argv + first + 1, argv + argc);
        const auto selected = capture::select_scenes(names);
        std::filesystem::create_directories(output);
        for (const auto *scene : selected) {
            // One Runtime per scene, at the scene's size; only one may exist at a time.
            kinetra::Runtime runtime("Kinetra capture", scene->width, scene->height);
            // Frames go to files, not to a viewer: nothing has to wait for a display. Every step
            // advances 1/60 s, so the statistics read 60 frames per second; a frame-time graph
            // reads the same 60 Hz, and is the same in every capture.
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
