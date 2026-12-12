#include "demo/presentation/session.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "launcher/applications.h"
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>

namespace {

int argument(const char *value, int minimum, int maximum) {
    return kinetra_lab::number_argument<int>(value, "Argument outside supported range", minimum, maximum);
}

/// A world seed in 0..4294967295, the range of `kinetra_dotio --seed` and `kinetra_i4sim --seed`.
std::uint32_t seed_argument(const std::string &value) {
    return kinetra_lab::number_argument<std::uint32_t>(value, "Invalid seed");
}

} // namespace

int main(int argc, char **argv) {
    try {
        launcher::Options options{demo::default_agent_count, 0, dotio::default_difficulty};
        int frame_limit = 0;
        std::optional<launcher::Variant> initial_variant;
        std::optional<demo::Scenario> demo_scenario;
        std::optional<std::uint32_t> seed;
        std::optional<std::string> data;
        bool difficulty_given = false;
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--variant" && i + 1 < argc) {
                const std::string value = argv[++i];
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
            } else if (option == "--difficulty" && i + 1 < argc) {
                options.dotio_difficulty = dotio::difficulty_index(argv[++i]);
                difficulty_given = true;
            } else if (option == "--scenario" && i + 1 < argc)
                demo_scenario = demo::parse_scenario(argv[++i]);
            else if (option == "--agents" && i + 1 < argc)
                options.agents = argument(argv[++i], 0, 300);
            else if (option == "--seed" && i + 1 < argc)
                seed = seed_argument(argv[++i]);
            else if (option == "--frames" && i + 1 < argc)
                frame_limit = argument(argv[++i], 1, 100000);
            else if (option == "--data" && i + 1 < argc)
                data = argv[++i];
            else
                throw std::invalid_argument(
                    "Usage: kinetra [--variant demo|dotio|i4sim|evo] [--difficulty "
                    "easy|medium|hard] [--scenario terrain|gravity|maze|doorway|corridor|"
                    "crossing|circle|bottleneck|chaos|fleet|swarm] [--agents 0..300] "
                    "[--seed 0..4294967295] [--frames 1..100000] [--data DIR|memory]");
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
        std::optional<kinetra::LaunchSelection> initial;
        if (initial_variant)
            initial = launcher::selection(*initial_variant, options);
        const int frames = kinetra::run_launcher(runtime, launcher::applications(options), initial,
                                                 frame_limit, launcher::bindings);
        std::cout << frames << " frames\n";
    } catch (const std::exception &error) {
        std::cerr << "Kinetra: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
