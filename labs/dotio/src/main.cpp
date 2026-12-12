#include "dotio/application.h"
#include "dotio/presentation/session.h"
#include "dotio/zoom.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/inspector_trace.h"
#include "launcher/alone.h"
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>

namespace {
void trace_enemy(std::uint32_t seed, std::size_t difficulty, std::uint64_t ticks, const std::string &id) {
    using kinetra_lab::inspector_argument;
    const auto dash = id.find('-');
    if (dash == std::string::npos)
        throw std::invalid_argument("Expected the enemy's slot and generation");
    const auto slot = inspector_argument<std::size_t>(id.substr(0, dash));
    const auto generation = inspector_argument<std::uint64_t>(id.substr(dash + 1));
    dotio::Application application(seed, static_cast<dotio::Difficulty>(difficulty));
    if (slot >= application.simulation().get_enemies().get_size())
        throw std::invalid_argument("Unknown enemy slot");
    kinetra::Camera2D camera;
    camera.pixels_per_unit = dotio::initial_zoom;
    const auto title = "ENEMY " + id;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        application.advance(dotio::Application::tick_seconds, {}, camera);
        const auto snapshot = application.inspect_enemy(slot, generation);
        kinetra_lab::write_inspector_tick(std::cout, tick + 1, title, snapshot ? &*snapshot : nullptr,
                                          application.systems_off());
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        int frames = 0;
        auto difficulty = dotio::default_difficulty;
        std::optional<std::uint32_t> seed;
        std::uint64_t ticks = 0;
        std::optional<std::string> inspect;
        std::optional<std::string> data;
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--difficulty" && i + 1 < argc)
                difficulty = dotio::difficulty_index(argv[++i]);
            else if (option == "--frames" && i + 1 < argc)
                frames = kinetra_lab::number_argument<int>(argv[++i], "Invalid frame count", 1);
            else if (option == "--seed" && i + 1 < argc)
                seed = kinetra_lab::number_argument<std::uint32_t>(argv[++i], "Invalid seed");
            else if (option == "--ticks" && i + 1 < argc)
                ticks = kinetra_lab::inspector_argument<std::uint64_t>(argv[++i]);
            else if (option == "--inspect" && i + 1 < argc)
                inspect = argv[++i];
            else if (option == "--data" && i + 1 < argc)
                data = argv[++i];
            else
                throw std::invalid_argument("Usage: kinetra_dotio [--difficulty easy|medium|hard] [--seed N] "
                                            "[--data DIR|memory] "
                                            "[--frames N | --ticks N --inspect SLOT-GENERATION]");
        }
        if (inspect || ticks) {
            if (!inspect || ticks == 0 || !seed || frames)
                throw std::invalid_argument(
                    "--inspect requires --seed N and positive --ticks N instead of --frames");
            trace_enemy(*seed, difficulty, ticks, *inspect);
            return 0;
        }
        kinetra::Runtime runtime("Dotio");
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        // The same seed replays the same world and enemies; print it so a run can be repeated.
        const auto chosen = seed ? *seed : std::random_device{}();
        std::cout << "Simulation seed: " << chosen << '\n';
        // Alone, DIFFICULTY opens Dotio's own page instead of ending the program. Every start of
        // the run shares one helper memory, as in the launcher, with the run's store.
        const auto store = kinetra_lab::run_store(data);
        const launcher::Options options{.seed = chosen,
                                        .dotio_difficulty = difficulty,
                                        .guide = kinetra_lab::guide_memory(store),
                                        .store = store};
        launcher::run_alone(runtime, launcher::Variant::dotio, options,
                            dotio::create_session(chosen, difficulty, options.guide), frames);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
