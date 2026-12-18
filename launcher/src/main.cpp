#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"
#include "launcher/applications.h"
#include <array>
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

/// The names of `--variant`, in launcher::Variant's order.
const std::array<std::string, 4> variant_names{"demo", "dotio", "i4sim", "evo"};

/// The exit code of a scene file that cannot be read or has problems, as kinetra_demo's.
constexpr int broken_scene = 2;

/// Reads Demo's scene file at `path` into `options`; or prints why it cannot play, every problem as
/// `<path><where>: <message>`, and returns false.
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
    // Demo's reader names broken JSON's line and column; a file of another format is a problem
    // at its format. Dotio has difficulties, no scene files (#941).
    auto scene = demo::read_scene(text);
    auto problems = scene.problems;
    if (json.is_object() && format != demo::scene_format)
        problems = {{"/format", "is not " + std::string(demo::scene_format)}};
    else if (scene.playable())
        options.demo_file = std::move(scene);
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
        std::optional<launcher::EvoHabitat> evo_habitat;
        std::optional<std::uint32_t> seed;
        std::optional<std::string> data;
        std::optional<std::string> scene;
        bool difficulty_given = false;
        kinetra_lab::LogOptions log_options;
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
            } else if (option == "--habitat" && i + 1 < arguments.size()) {
                evo_habitat = launcher::evo_habitat_named(arguments[++i]);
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
            else if (i + 1 < arguments.size() &&
                     kinetra_lab::log_argument(option, arguments[i + 1], log_options))
                ++i;
            else
                throw std::invalid_argument(
                    "Usage: kinetra [--variant demo|dotio|i4sim|evo] [--difficulty "
                    "easy|medium|hard|legendary] [--scenario terrain|gravity|maze|doorway|corridor|"
                    "crossing|circle|bottleneck|chaos|fleet|swarm] [--habitat NAME] [--agents 0..300] "
                    "[--seed 0..4294967295] [--frames 1..100000] [--data DIR|memory] [--scene FILE] " +
                    std::string(kinetra_lab::log_usage));
        }
        // Demo's scene file, read before anything opens, so a broken one stops here with every
        // problem.
        if (scene) {
            if (initial_variant || demo_scenario || difficulty_given || evo_habitat)
                throw std::invalid_argument("--scene starts Demo's scene file: no --variant, --scenario, "
                                            "--difficulty or --habitat with it");
            if (!read_scene_file(*scene, options))
                return broken_scene;
        }
        // Evo's world by name, which starts Evo as --scenario starts Demo.
        if (evo_habitat) {
            if (initial_variant && *initial_variant != launcher::Variant::evo)
                throw std::invalid_argument("--habitat is available for Evo");
            initial_variant = launcher::Variant::evo;
            options.evo_habitat = *evo_habitat;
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
        // The same seed starts every application with the same world; print it so a run can
        // be repeated with --seed.
        options.seed = seed ? *seed : std::random_device{}();
        // The run's log, before the window, so the runtime's warnings land in it.
        kinetra_lab::RunLog run_log(log_options, "launcher", options.seed, std::cerr);
        run_log.log().info(
            "launcher.run", "configuration",
            {{"variant",
              initial_variant ? variant_names.at(static_cast<std::size_t>(*initial_variant)) : std::string()},
             {"agents", options.agents},
             {"difficulty", options.dotio_difficulty},
             {"scenario", options.demo_scenario},
             {"scene", scene.value_or(std::string())},
             {"frames", frame_limit}});
        options.log = &run_log.log();
        kinetra::Runtime runtime{std::string(kinetra::launcher_window_title), kinetra_lab::window_width,
                                 kinetra_lab::window_height, &run_log.log()};
        // The menu's clicks sound as the saved SOUND says before any lab applies it.
        runtime.audio().apply(*options.settings->sound());
        std::cout << "World seed: " << options.seed << '\n';
#ifdef __EMSCRIPTEN__
        // The page's storage is no folder a person copies: MY DATA exports and imports a file, and
        // IMPORT takes a scene file of Demo into its scenes (#502, step 6).
        options.page_files = kinetra_lab::page_files();
#endif
        // MY DATA in every lab's settings panel (#937).
        options.my_data = true;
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
