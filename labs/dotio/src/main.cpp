#include "dotio/application.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/zoom.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#include "launcher/alone.h"
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>

namespace {
void trace_enemy(std::uint32_t seed, const dotio::Balance &balance, std::uint64_t ticks,
                 const std::string &id, kinetra::Log &log) {
    using kinetra_lab::inspector_argument;
    const auto dash = id.find('-');
    if (dash == std::string::npos)
        throw std::invalid_argument("Expected the enemy's slot and generation");
    const auto slot = inspector_argument<std::size_t>(id.substr(0, dash));
    const auto generation = inspector_argument<std::uint64_t>(id.substr(dash + 1));
    dotio::Application application(seed, balance);
    if (slot >= application.simulation().get_enemies().get_size())
        throw std::invalid_argument("Unknown enemy slot");
    kinetra::Camera2D camera;
    camera.pixels_per_unit = dotio::initial_zoom;
    const auto title = "ENEMY " + id;
    std::optional<bool> present;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        log.set_time({tick + 1, 0});
        application.advance(dotio::Application::tick_seconds, {}, camera);
        const auto snapshot = application.inspect_enemy(slot, generation);
        // Whether the enemy is there at the first tick, then its coming and going, once each time.
        if (present != snapshot.has_value()) {
            present = snapshot.has_value();
            log.info("dotio.inspect", *present ? "enemy present" : "enemy absent", {{"enemy", id}});
        }
        kinetra_lab::write_inspector_tick(std::cout, tick + 1, title, snapshot ? &*snapshot : nullptr,
                                          application.systems_off());
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        // UTF-8 on every platform: the narrow argv holds the code page on Windows (#925).
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0;
        auto difficulty = dotio::default_difficulty;
        bool difficulty_given = false;
        std::optional<std::uint32_t> seed;
        std::uint64_t ticks = 0;
        std::optional<std::string> inspect;
        std::optional<std::string> data;
        kinetra_lab::LogOptions log_options;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--difficulty" && i + 1 < arguments.size()) {
                difficulty = dotio::difficulty_index(arguments[++i]);
                difficulty_given = true;
            } else if (option == "--frames" && i + 1 < arguments.size())
                frames = kinetra_lab::number_argument<int>(arguments[++i], "Invalid frame count", 1);
            else if (option == "--seed" && i + 1 < arguments.size())
                seed = kinetra_lab::number_argument<std::uint32_t>(arguments[++i], "Invalid seed");
            else if (option == "--ticks" && i + 1 < arguments.size())
                ticks = kinetra_lab::inspector_argument<std::uint64_t>(arguments[++i]);
            else if (option == "--inspect" && i + 1 < arguments.size())
                inspect = arguments[++i];
            else if (option == "--data" && i + 1 < arguments.size())
                data = arguments[++i];
            else if (i + 1 < arguments.size() &&
                     kinetra_lab::log_argument(option, arguments[i + 1], log_options))
                ++i;
            else
                throw std::invalid_argument("Usage: kinetra_dotio [--difficulty easy|medium|hard|legendary] "
                                            "[--seed N] [--data DIR|memory] "
                                            "[--frames N | --ticks N --inspect SLOT-GENERATION] " +
                                            std::string(kinetra_lab::log_usage));
        }
        if (inspect || ticks) {
            if (!inspect || ticks == 0 || !seed || frames)
                throw std::invalid_argument(
                    "--inspect requires --seed N and positive --ticks N instead of --frames");
            kinetra_lab::RunLog run_log(log_options, "dotio", *seed, std::cerr);
            run_log.log().info("dotio.run", "configuration",
                               {{"mode", "inspect"},
                                {"difficulty", std::string(dotio::difficulty_presets.at(difficulty).name)},
                                {"ticks", ticks},
                                {"enemy", *inspect}});
            trace_enemy(*seed, dotio::Balance(static_cast<dotio::Difficulty>(difficulty)), ticks, *inspect,
                        run_log.log());
            run_log.log().info("dotio.run", "ended", {{"ticks", ticks}});
            return 0;
        }
        // The run's store, made before the window opens, so a refused `--data` opens none.
        const auto store = kinetra_lab::run_store(data);
        // Without `--difficulty`, the difficulty last started (dotio/presentation/settings_file.h).
        if (!difficulty_given)
            difficulty = dotio::saved_difficulty(*store).value_or(difficulty);
        // The same seed replays the same world and enemies; print it so a run can be repeated.
        const auto chosen = seed ? *seed : std::random_device{}();
        // The run's log, before the window, so the runtime's warnings land in it.
        kinetra_lab::RunLog run_log(log_options, "dotio", chosen, std::cerr);
        run_log.log().info("dotio.run", "configuration",
                           {{"mode", "window"},
                            {"difficulty", std::string(dotio::difficulty_presets.at(difficulty).name)},
                            {"frames", frames}});
        kinetra::Runtime runtime("Dotio", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        std::cout << "Simulation seed: " << chosen << '\n';
        // Alone, DIFFICULTY opens Dotio's own page instead of ending the program. Every start of
        // the run shares one helper memory, as in the launcher, with the run's store and settings.
        const launcher::Options options{.seed = chosen,
                                        .dotio_difficulty = difficulty,
                                        .guide = kinetra_lab::guide_memory(store, "dotio"),
                                        .store = store,
                                        .log = &run_log.log()};
        run_log.log().info(
            "dotio.session", "started",
            {{"name", std::string(dotio::difficulty_presets.at(difficulty).name)}, {"seed", chosen}});
        launcher::run_alone(runtime, launcher::Variant::dotio, options,
                            dotio::create_session(chosen, difficulty, options.guide), frames);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
