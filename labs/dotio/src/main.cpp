#include "dotio/application.h"
#include "dotio/presentation/balance_file.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/zoom.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/storage.h"
#include "launcher/alone.h"
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
/// The balance file at `path`, or nothing after printing every problem as `<path><where>: <message>`.
std::optional<dotio::Balance> read_scene(const std::string &path) {
    std::ifstream file(kinetra_lab::utf8_path(path), std::ios::binary);
    if (!file) {
        std::cerr << path << ": could not be read\n";
        return std::nullopt;
    }
    std::ostringstream text;
    text << file.rdbuf();
    auto decoded = dotio::read_balance(text.str());
    for (const auto &problem : decoded.problems)
        std::cerr << path << problem.where << ": " << problem.message << '\n';
    if (!decoded.playable())
        return std::nullopt;
    return decoded.balance;
}

void trace_enemy(std::uint32_t seed, const dotio::Balance &balance, std::uint64_t ticks,
                 const std::string &id) {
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
        // UTF-8 on every platform: the narrow argv holds the code page on Windows (#925).
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0;
        auto difficulty = dotio::default_difficulty;
        bool difficulty_given = false;
        std::optional<std::uint32_t> seed;
        std::uint64_t ticks = 0;
        std::optional<std::string> inspect;
        std::optional<std::string> data;
        std::optional<std::string> scene;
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
            else if (option == "--scene" && i + 1 < arguments.size())
                scene = arguments[++i];
            else
                throw std::invalid_argument(
                    "Usage: kinetra_dotio [--difficulty easy|medium|hard | --scene FILE] "
                    "[--seed N] [--data DIR|memory] "
                    "[--frames N | --ticks N --inspect SLOT-GENERATION]");
        }
        if (scene && difficulty_given)
            throw std::invalid_argument(
                "--scene and --difficulty exclude each other: a balance file names its base");
        // A person's balance file: every problem printed, and exit code 2 on any.
        auto balance = dotio::Balance(static_cast<dotio::Difficulty>(difficulty));
        if (scene) {
            const auto read = read_scene(*scene);
            if (!read)
                return 2;
            balance = *read;
            difficulty = static_cast<std::size_t>(balance.difficulty);
        }
        if (inspect || ticks) {
            if (!inspect || ticks == 0 || !seed || frames)
                throw std::invalid_argument(
                    "--inspect requires --seed N and positive --ticks N instead of --frames");
            trace_enemy(*seed, balance, ticks, *inspect);
            return 0;
        }
        // The run's store, made before the window opens, so a refused `--data` opens none.
        const auto store = kinetra_lab::run_store(data);
        // Without `--difficulty`, the difficulty last started (dotio/presentation/settings_file.h).
        if (!difficulty_given && !scene)
            difficulty = dotio::saved_difficulty(*store).value_or(difficulty);
        kinetra::Runtime runtime("Dotio");
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        // The same seed replays the same world and enemies; print it so a run can be repeated.
        const auto chosen = seed ? *seed : std::random_device{}();
        std::cout << "Simulation seed: " << chosen << '\n';
        // Alone, DIFFICULTY opens Dotio's own page instead of ending the program. Every start of
        // the run shares one helper memory, as in the launcher, with the run's store and settings.
        const launcher::Options options{.seed = chosen,
                                        .dotio_difficulty = difficulty,
                                        .guide = kinetra_lab::guide_memory(store, "dotio"),
                                        .store = store};
        launcher::run_alone(runtime, launcher::Variant::dotio, options,
                            scene ? dotio::create_session(chosen, balance, true, options.guide)
                                  : dotio::create_session(chosen, difficulty, options.guide),
                            frames);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
