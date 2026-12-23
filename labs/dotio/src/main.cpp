#include "dotio/application.h"
#include "dotio/control.h"
#include "dotio/snapshot.h"
#include "dotio/zoom.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/record.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#ifdef DOTIO_RUNTIME
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "launcher/alone.h"
#endif
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>

namespace {
void trace_enemy(std::uint32_t seed, const dotio::Balance &balance, std::uint64_t ticks,
                 const std::string &id, kinetra_lab::RunLog &run_log) {
    const auto [slot, generation] = dotio::inspected_enemy(id);
    kinetra::Log &log = run_log.log();
    dotio::Application application(seed, balance);
    if (slot >= application.simulation().get_enemies().get_size())
        throw std::invalid_argument("Unknown enemy slot");
    kinetra::Camera2D camera;
    camera.pixels_per_unit = dotio::initial_zoom;
    const auto title = "ENEMY " + id;
    std::optional<bool> present;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        log.set_time({tick + 1, 0});
        kinetra_lab::guarded_tick(
            &run_log,
            [&application, tick](std::ostream &out) { dotio::store_snapshot(out, application, tick); },
            [&] { application.advance(dotio::Application::tick_seconds, {}, camera); });
        const auto snapshot = application.inspect_enemy(slot, generation);
        if (present != snapshot.has_value()) {
            present = snapshot.has_value();
            log.info("dotio.inspect", *present ? "enemy present" : "enemy absent", {{"enemy", id}});
        }
        kinetra_lab::write_inspector_tick(std::cout, tick + 1, title, snapshot ? &*snapshot : nullptr,
                                          application.systems_off());
    }
}
std::optional<std::filesystem::path> record_path(const std::optional<std::string> &path) {
    if (!path)
        return std::nullopt;
    return kinetra_lab::utf8_path(*path);
}
void control_run(std::uint32_t seed, dotio::Difficulty difficulty, std::uint16_t port, kinetra::Log &log,
                 const std::optional<std::string> &record) {
    dotio::ControlledRun run(seed, difficulty, &log);
    kinetra::RunRecord header{.kind = std::string(dotio::record_kind),
                              .version = dotio::record_version,
                              .seed = seed,
                              .config = {{"difficulty", std::string(dotio::difficulty_word(difficulty))}}};
    kinetra_lab::control_and_record(run, port, record_path(record), std::move(header), std::cerr);
}
int replay(const kinetra_lab::RecordOptions &options, const kinetra_lab::LogOptions &log_options) {
    const auto record = kinetra_lab::read_record(kinetra_lab::utf8_path(*options.replay), dotio::record_kind,
                                                 dotio::record_version);
    const auto seed = kinetra_lab::record_seed(record);
    const auto difficulty = dotio::parse_difficulty(kinetra_lab::record_setting(record, "difficulty"));
    kinetra_lab::RunLog run_log(log_options, "dotio", seed, std::cerr);
    run_log.log().info("dotio.run", "configuration",
                       {{"mode", "replay"}, {"difficulty", std::string(dotio::difficulty_word(difficulty))}});
    dotio::ControlledRun run(seed, difficulty, &run_log.log());
    const int code =
        kinetra_lab::replay_and_report(run, record, options.to, record_path(options.record), std::cout);
    run_log.log().info("dotio.run", "ended", {{"ticks", run.ticks()}});
    return code;
}
}

int main(int argc, char **argv) {
    try {
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0;
        auto difficulty = dotio::default_difficulty;
        [[maybe_unused]] bool difficulty_given = false;
        std::optional<std::uint32_t> seed;
        std::uint64_t ticks = 0;
        std::optional<std::string> inspect;
        std::optional<std::string> data;
        kinetra_lab::LogOptions log_options;
        kinetra_lab::ControlOptions control_options;
        kinetra_lab::RecordOptions record_options;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--difficulty" && i + 1 < arguments.size()) {
                difficulty = static_cast<std::size_t>(dotio::parse_difficulty(arguments[++i]));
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
                     (kinetra_lab::log_argument(option, arguments[i + 1], log_options) ||
                      kinetra_lab::control_argument(option, arguments[i + 1], control_options) ||
                      kinetra_lab::record_argument(option, arguments[i + 1], record_options)))
                ++i;
            else
                throw std::invalid_argument(
                    "Usage: kinetra_dotio [--difficulty easy|medium|hard|legendary] "
                    "[--seed N] [--data DIR|memory] "
                    "[--frames N | --ticks N --inspect SLOT-GENERATION | --control-port N] " +
                    std::string(kinetra_lab::record_usage) + ' ' + std::string(kinetra_lab::log_usage));
        }
        kinetra_lab::check_record_options(record_options, control_options.port.has_value());
        if (record_options.replay) {
            if (inspect || ticks || frames || data || seed || difficulty_given)
                throw std::invalid_argument("--replay FILE takes its seed and difficulty from the record: it "
                                            "takes only --to, --record, --log and --log-level");
            return replay(record_options, log_options);
        }
        if (control_options.port) {
            if (inspect || ticks || frames || data)
                throw std::invalid_argument(
                    "--control-port runs without a window: it takes only --difficulty, "
                    "--seed, --record, --log and --log-level");
            const auto chosen = seed ? *seed : std::random_device{}();
            kinetra_lab::RunLog run_log(log_options, "dotio", chosen, std::cerr);
            run_log.log().info("dotio.run", "configuration",
                               {{"mode", "control"},
                                {"difficulty", std::string(dotio::difficulty_presets.at(difficulty).name)},
                                {"port", *control_options.port}});
            std::cerr << "Simulation seed: " << chosen << '\n';
            control_run(chosen, static_cast<dotio::Difficulty>(difficulty), *control_options.port,
                        run_log.log(), record_options.record);
            run_log.log().info("dotio.run", "ended", {});
            return 0;
        }
#ifndef DOTIO_RUNTIME
        if (!inspect && !ticks)
            throw std::invalid_argument(
                "This build has no window: run --seed N --ticks N --inspect SLOT-GENERATION, "
                "or --control-port N");
#endif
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
                        run_log);
            run_log.log().info("dotio.run", "ended", {{"ticks", ticks}});
            return 0;
        }
#ifdef DOTIO_RUNTIME
        const auto store = kinetra_lab::run_store(data);
        if (!difficulty_given)
            difficulty = dotio::saved_difficulty(*store).value_or(difficulty);
        const auto chosen = seed ? *seed : std::random_device{}();
        kinetra_lab::RunLog run_log(log_options, "dotio", chosen, std::cerr);
        run_log.log().info("dotio.run", "configuration",
                           {{"mode", "window"},
                            {"difficulty", std::string(dotio::difficulty_presets.at(difficulty).name)},
                            {"frames", frames}});
        kinetra::Runtime runtime("Dotio", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        runtime.camera.pixels_per_unit = dotio::initial_zoom;
        std::cout << "Simulation seed: " << chosen << '\n';
        const launcher::Options options{.seed = chosen,
                                        .dotio_difficulty = difficulty,
                                        .guide = kinetra_lab::window_guide_memory(store, "dotio"),
                                        .store = store,
                                        .log = &run_log.log()};
        run_log.log().info(
            "dotio.session", "started",
            {{"name", std::string(dotio::difficulty_presets.at(difficulty).name)}, {"seed", chosen}});
        launcher::run_alone(runtime, launcher::Variant::dotio, options,
                            dotio::create_session(chosen, difficulty, options.guide), frames);
#endif
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
