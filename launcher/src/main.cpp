#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "dotio/presentation/balance_file.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"
#include "launcher/applications.h"
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

int argument(std::string_view value, int minimum, int maximum) {
    return kinetra_lab::number_argument<int>(value, "Argument outside supported range", minimum, maximum);
}

/// A world seed in 0..4294967295, the range of `kinetra_dotio --seed` and `kinetra_i4sim --seed`.
std::uint32_t seed_argument(const std::string &value) {
    return kinetra_lab::number_argument<std::uint32_t>(value, "Invalid seed");
}

/// The exit code of a scene file that cannot be read or has problems, as kinetra_demo's and
/// kinetra_dotio's.
constexpr int broken_scene = 2;

/// Reads the scene file at `path` into `options` by its format, Demo's scene or Dotio's balance;
/// or prints why it cannot play, every problem as `<path><where>: <message>`, and returns false.
bool read_scene_file(const std::string &path, launcher::Options &options) {
    std::ifstream file(kinetra_lab::utf8_path(path), std::ios::binary);
    if (!file) {
        std::cerr << path << ": could not be read\n";
        return false;
    }
    std::ostringstream read;
    read << file.rdbuf();
    const auto text = read.str();
    const auto json = nlohmann::json::parse(text, nullptr, false);
    const auto format = json.is_object() && json.contains("format") && json["format"].is_string()
                            ? json["format"].get<std::string>()
                            : std::string();
    std::vector<kinetra_lab::SceneProblem> problems;
    if (format == dotio::balance_format) {
        auto balance = dotio::read_balance(text);
        problems = balance.problems;
        if (balance.playable())
            options.dotio_file = std::move(balance);
    } else {
        // Demo's reader names broken JSON's line and column; a file of neither lab is a problem
        // at its format.
        auto scene = demo::read_scene(text);
        problems = scene.problems;
        if (json.is_object() && format != demo::scene_format)
            problems = {{"/format", "is not " + std::string(demo::scene_format) + " or " +
                                        std::string(dotio::balance_format)}};
        else if (scene.playable())
            options.demo_file = std::move(scene);
    }
    for (const auto &problem : problems)
        std::cerr << path << problem.where << ": " << problem.message << '\n';
    return problems.empty();
}

} // namespace

int main(int argc, char **argv) {
    try {
        // UTF-8 on every platform: the narrow argv holds the code page on Windows (#925).
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        launcher::Options options{demo::default_agent_count, 0, dotio::default_difficulty};
        int frame_limit = 0;
        std::optional<launcher::Variant> initial_variant;
        std::optional<demo::Scenario> demo_scenario;
        std::optional<std::uint32_t> seed;
        std::optional<std::string> data;
        std::optional<std::string> scene;
        bool difficulty_given = false;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--variant" && i + 1 < arguments.size()) {
                const std::string &value = arguments[++i];
                if (value == "demo")
                    initial_variant = launcher::Variant::demo;
                else if (value == "dotio")
                    initial_variant = launcher::Variant::dotio;
                else if (value == "i4sim")
                    initial_variant = launcher::Variant::i4sim;
                else if (value == "evo")
                    initial_variant = launcher::Variant::evo;
                else
                    throw std::invalid_argument("Variant must be demo, dotio, i4sim or evo");
            } else if (option == "--difficulty" && i + 1 < arguments.size()) {
                options.dotio_difficulty = dotio::difficulty_index(arguments[++i]);
                difficulty_given = true;
            } else if (option == "--scenario" && i + 1 < arguments.size())
                demo_scenario = demo::parse_scenario(arguments[++i]);
            else if (option == "--agents" && i + 1 < arguments.size())
                options.agents = argument(arguments[++i], 0, 300);
            else if (option == "--seed" && i + 1 < arguments.size())
                seed = seed_argument(arguments[++i]);
            else if (option == "--frames" && i + 1 < arguments.size())
                frame_limit = argument(arguments[++i], 1, 100000);
            else if (option == "--data" && i + 1 < arguments.size())
                data = arguments[++i];
            else if (option == "--scene" && i + 1 < arguments.size())
                scene = arguments[++i];
            else
                throw std::invalid_argument(
                    "Usage: kinetra [--variant demo|dotio|i4sim|evo] [--difficulty "
                    "easy|medium|hard] [--scenario terrain|gravity|maze|doorway|corridor|"
                    "crossing|circle|bottleneck|chaos|fleet|swarm] [--agents 0..300] "
                    "[--seed 0..4294967295] [--frames 1..100000] [--data DIR|memory] [--scene FILE]");
        }
        // A scene file names its lab, and is read before anything opens, so a broken one stops
        // here with every problem.
        if (scene) {
            if (initial_variant || demo_scenario || difficulty_given)
                throw std::invalid_argument(
                    "--scene starts the lab its file names: no --variant, --scenario or "
                    "--difficulty with it");
            if (!read_scene_file(*scene, options))
                return broken_scene;
        }
        if (demo_scenario) {
            if (initial_variant && *initial_variant != launcher::Variant::demo)
                throw std::invalid_argument("--scenario is available for Demo");
            initial_variant = launcher::Variant::demo;
            options.demo_scenario = static_cast<std::size_t>(*demo_scenario);
        }
        // One store for the run, which every lab's memory shares (GuideMemory::store).
        options.store = kinetra_lab::run_store(data);
        // The run's saved settings, which every lab shares; without `--difficulty`, Dotio starts
        // at the difficulty last started (dotio/presentation/settings_file.h).
        options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
        if (!difficulty_given)
            options.dotio_difficulty =
                dotio::saved_difficulty(*options.store).value_or(options.dotio_difficulty);
        kinetra::Runtime runtime{std::string(kinetra::launcher_window_title)};
        // The menu's clicks sound as the saved SOUND says before any lab applies it.
        runtime.audio().apply(*options.settings->sound());
        // The same seed starts every application with the same world; print it so a run can
        // be repeated with --seed.
        options.seed = seed ? *seed : std::random_device{}();
        std::cout << "World seed: " << options.seed << '\n';
#ifdef __EMSCRIPTEN__
        // Browser storage is no file a text editor opens: MY SCENES and SAVE AS FILE wait for a page
        // that uploads and downloads one (#502, step 6).
        options.scene_files = false;
        // The page's storage is no folder a person copies: MY DATA exports and imports a file.
        options.page_files = kinetra_lab::page_files();
#endif
        auto registrations = launcher::applications(options);
        std::optional<kinetra::LaunchSelection> initial;
        if (initial_variant)
            initial = launcher::selection(*initial_variant, options);
        else if (scene)
            initial = launcher::scene_selection(options, registrations);
        const int frames = kinetra::run_launcher(runtime, std::move(registrations), initial, frame_limit,
                                                 launcher::bindings);
        std::cout << frames << " frames\n";
    } catch (const std::exception &error) {
        std::cerr << "Kinetra: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
