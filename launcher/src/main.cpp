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
#include "launcher/attract.h"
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

std::uint32_t seed_argument(const std::string &value) {
    return kinetra_lab::number_argument<std::uint32_t>(value, "Invalid seed");
}

constexpr std::array<std::string_view, 6> variant_names{"demo", "dotio",   "i4sim",
                                                        "evo",  "reversi", "skatepark"};

std::optional<launcher::Variant> variant_named(std::string_view value) {
    for (std::size_t i = 0; i < variant_names.size(); ++i)
        if (variant_names[i] == value)
            return static_cast<launcher::Variant>(i);
    return std::nullopt;
}

constexpr int broken_scene = 2;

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

}

int main(int argc, char **argv) {
    try {
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        launcher::Options options{demo::default_agent_count, 0, dotio::default_difficulty};
        int frame_limit = 0;
        std::optional<launcher::Variant> initial_variant;
        std::optional<demo::Scenario> demo_scenario;
        std::optional<launcher::EvoHabitat> evo_habitat;
        std::optional<evo::Region> evo_start;
        std::optional<reversi::Opponent> reversi_opponent;
        std::optional<std::uint32_t> seed;
        std::optional<std::string> data;
        std::optional<std::string> scene;
        bool difficulty_given = false;
        kinetra_lab::LogOptions log_options;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--variant" && i + 1 < arguments.size()) {
                initial_variant = variant_named(arguments[++i]);
                if (!initial_variant)
                    throw std::invalid_argument(
                        "Variant must be demo, dotio, i4sim, evo, reversi or skatepark");
            } else if (option == "--difficulty" && i + 1 < arguments.size()) {
                options.dotio_difficulty = dotio::difficulty_index(arguments[++i]);
                difficulty_given = true;
            } else if (option == "--habitat" && i + 1 < arguments.size()) {
                evo_habitat = launcher::evo_habitat_named(arguments[++i]);
            } else if (option == "--start" && i + 1 < arguments.size()) {
                evo_start = evo::region_named(arguments[++i]);
                if (!evo_start)
                    throw std::invalid_argument("Start must be meadow, maze, rift or river");
            } else if (option == "--after" && i + 1 < arguments.size()) {
                options.evo_after = argument(arguments[++i], 1, 3600);
            } else if (option == "--opponent" && i + 1 < arguments.size()) {
                reversi_opponent = reversi::opponent_named(arguments[++i]);
            } else if (option == "--color" && i + 1 < arguments.size()) {
                options.reversi_color = reversi::side_named(arguments[++i]);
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
                    "Usage: kinetra [--variant demo|dotio|i4sim|evo|reversi|skatepark] [--difficulty "
                    "easy|medium|hard|legendary] [--scenario " +
                    demo::scenario_choices() +
                    "] [--habitat NAME] [--start "
                    "meadow|maze|rift|river] [--after 1..3600] [--opponent NAME] "
                    "[--color black|white] [--agents 0..300] "
                    "[--seed 0..4294967295] [--frames 1..100000] [--data DIR|memory] [--scene FILE] " +
                    std::string(kinetra_lab::log_usage));
        }
        if (scene) {
            if (initial_variant || demo_scenario || difficulty_given || evo_habitat || reversi_opponent ||
                options.reversi_color)
                throw std::invalid_argument("--scene starts Demo's scene file: no --variant, --scenario, "
                                            "--difficulty, --habitat, --opponent or --color with it");
            if (!read_scene_file(*scene, options))
                return broken_scene;
        }
        if (evo_habitat) {
            if (initial_variant && *initial_variant != launcher::Variant::evo)
                throw std::invalid_argument("--habitat is available for Evo");
            initial_variant = launcher::Variant::evo;
            options.evo_habitat = *evo_habitat;
        }
        if (evo_start && evo_habitat)
            throw std::invalid_argument("--start chooses a place of Evo's large world: no --habitat with it");
        if (evo_start)
            options.evo_habitat = launcher::evo_habitat_at(*evo_start);
        if (evo_start || options.evo_after > 0) {
            if (scene || (initial_variant && *initial_variant != launcher::Variant::evo))
                throw std::invalid_argument("--start and --after are available for Evo");
            initial_variant = launcher::Variant::evo;
        }
        if (reversi_opponent || options.reversi_color) {
            if (initial_variant && *initial_variant != launcher::Variant::reversi)
                throw std::invalid_argument("--opponent and --color are available for Reversi");
            initial_variant = launcher::Variant::reversi;
            options.reversi_opponent = reversi_opponent.value_or(options.reversi_opponent);
        }
        if (demo_scenario) {
            if (initial_variant && *initial_variant != launcher::Variant::demo)
                throw std::invalid_argument("--scenario is available for Demo");
            initial_variant = launcher::Variant::demo;
            options.demo_scenario = static_cast<std::size_t>(*demo_scenario);
        }
        options.store = kinetra_lab::run_store(data);
        options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
        if (!difficulty_given)
            options.dotio_difficulty =
                dotio::saved_difficulty(*options.store).value_or(options.dotio_difficulty);
        options.seed = seed ? *seed : std::random_device{}();
        kinetra_lab::RunLog run_log(log_options, "launcher", options.seed, std::cerr);
        const std::string_view variant = initial_variant
                                             ? variant_names.at(static_cast<std::size_t>(*initial_variant))
                                             : std::string_view();
        run_log.log().info("launcher.run", "configuration",
                           {{"variant", std::string(variant)},
                            {"agents", options.agents},
                            {"difficulty", options.dotio_difficulty},
                            {"scenario", options.demo_scenario},
                            {"scene", scene.value_or(std::string())},
                            {"frames", frame_limit}});
        options.log = &run_log.log();
        kinetra::Runtime runtime{std::string(kinetra::launcher_window_title), kinetra_lab::window_width,
                                 kinetra_lab::window_height, &run_log.log()};
        runtime.audio().apply(*options.settings->sound());
        std::cout << "World seed: " << options.seed << '\n';
#ifdef __EMSCRIPTEN__
        options.page_files = kinetra_lab::page_files();
#endif
        options.my_data = true;
        options.gif = std::make_shared<kinetra_lab::GifPress>();
        options.evo_started = [](evo::Region start) {
            std::cout << "Start: " << evo::region_name(start) << '\n';
        };
        auto registrations = launcher::applications(options);
        std::optional<kinetra::LaunchSelection> initial;
        if (initial_variant)
            initial = launcher::selection(*initial_variant, options);
        else if (scene)
            initial = launcher::scene_selection(options, registrations);
        auto bindings = launcher::launcher_bindings(options);
        bindings.attract = launcher::attract(options, registrations);
        const int frames = kinetra::run_launcher(runtime, std::move(registrations), initial, frame_limit,
                                                 std::move(bindings));
        std::cout << frames << " frames\n";
    } catch (const std::exception &error) {
        std::cerr << "Kinetra: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
