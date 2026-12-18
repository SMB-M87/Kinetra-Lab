#include "i4sim/blueprint/scenario.h"
#include "i4sim/control.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/inspector.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#ifdef I4SIM_RUNTIME
#include "i4sim/presentation/session.h"
#include "launcher/alone.h"
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>

namespace {
/// A whole number of at most `maximum`: one error for a text that is no number, another for
/// a number the option does not take.
std::uint64_t argument(const std::string &text, std::uint64_t maximum) {
    const auto value = kinetra_lab::number_argument<std::uint64_t>(text, "Invalid numeric argument");
    if (value > maximum)
        throw std::invalid_argument("Argument outside supported range");
    return value;
}
} // namespace
int main(int argc, char **argv) {
    try {
        // UTF-8 on every platform: the narrow argv holds the code page on Windows (#925).
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        std::optional<std::filesystem::path> blueprint, output;
        std::optional<std::string> inspect;
        auto directory = i4sim::default_blueprint_directory();
        std::uint64_t ticks = 0;
        std::uint32_t seed = 42;
        // Only the windowed session reads --frames, --run and --data; a headless build still accepts
        // them, so one command line works with either build.
        [[maybe_unused]] int frames = 0;
        unsigned ups = 200;
        [[maybe_unused]] bool running = false;
        [[maybe_unused]] std::optional<std::string> data;
        kinetra_lab::LogOptions log_options;
        kinetra_lab::ControlOptions control_options;
        // Whether an option of the windowed session was given, which --control-port refuses.
        bool windowed_option = false;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--run") {
                running = true;
                windowed_option = true;
                continue;
            }
            if (i + 1 >= arguments.size())
                throw std::invalid_argument("Missing argument for " + option);
            const std::string &value = arguments[++i];
            if (option == "--blueprint")
                blueprint = kinetra_lab::utf8_path(value);
            else if (option == "--blueprints") {
                directory = kinetra_lab::utf8_path(value);
                windowed_option = true;
            } else if (option == "--output")
                output = kinetra_lab::utf8_path(value);
            else if (option == "--inspect")
                inspect = value;
            else if (option == "--seed")
                seed = std::uint32_t(argument(value, UINT32_MAX));
            else if (option == "--frames") {
                frames = int(argument(value, 100000));
                windowed_option = true;
            } else if (option == "--data") {
                data = value;
                windowed_option = true;
            } else if (option == "--ticks")
                ticks = argument(value, 100000000);
            else if (option == "--ups")
                ups = unsigned(argument(value, i4sim::most_updates_per_second));
            else if (!kinetra_lab::log_argument(option, value, log_options) &&
                     !kinetra_lab::control_argument(option, value, control_options))
                throw std::invalid_argument(
                    "Usage: kinetra_i4sim [--blueprint FILE] [--blueprints DIR] [--ticks N] [--output DIR] "
                    "[--seed N] [--frames N] [--run] [--ups N] [--inspect MOVER_ID_OR_INDEX] "
                    "[--data DIR|memory] [--control-port N] " +
                    std::string(kinetra_lab::log_usage));
        }
        if (ups == 0)
            throw std::invalid_argument("UPS must be in 1.." +
                                        std::to_string(i4sim::most_updates_per_second));
        if (control_options.port) {
            if (!blueprint || ticks || inspect || output || windowed_option)
                throw std::invalid_argument(
                    "--control-port runs a --blueprint FILE without a window: it takes "
                    "only --seed, --ups, --log and --log-level");
            kinetra_lab::RunLog run_log(log_options, "i4sim", seed, std::cerr);
            run_log.log().info("i4sim.run", "configuration",
                               {{"mode", "control"},
                                {"blueprint", kinetra_lab::utf8_text(blueprint->generic_u8string())},
                                {"ups", static_cast<std::uint64_t>(ups)},
                                {"port", *control_options.port}});
            i4sim::ControlledRun run(*blueprint, seed, ups, &run_log.log());
            kinetra::ControlInterpreter interpreter(run.target());
            kinetra_lab::run_controlled(
                *control_options.port, interpreter, run.controller().time(), run.quit_flag(),
                [&] { run.frame(); }, std::cerr);
            run_log.log().info("i4sim.run", "ended", {{"ticks", run.controller().simulation().ticks()}});
            return 0;
        }
        if (inspect && !ticks)
            throw std::invalid_argument("--inspect requires --blueprint FILE --ticks N");
        if (ticks) {
            if (!blueprint)
                throw std::invalid_argument("--ticks requires --blueprint FILE");
            kinetra_lab::RunLog run_log(log_options, "i4sim", seed, std::cerr);
            auto &log = run_log.log();
            log.info("i4sim.run", "configuration",
                     {{"mode", "ticks"},
                      {"blueprint", kinetra_lab::utf8_text(blueprint->generic_u8string())},
                      {"ticks", ticks},
                      {"ups", static_cast<std::uint64_t>(ups)},
                      {"inspect", inspect.value_or(std::string())}});
            i4sim::Simulation simulation(i4sim::load_blueprint(*blueprint), seed);
            if (const auto scenario = i4sim::load_scenario(*blueprint))
                i4sim::apply_scenario(*scenario, simulation);
            simulation.updates_per_second(ups);
            std::optional<std::size_t> mover;
            if (inspect)
                mover = i4sim::inspected_mover(simulation, *inspect);
            // The events go to the log only when it takes them: recording only observes.
            const bool log_events = log.enabled(i4sim::events_category, kinetra::LogLevel::info);
            if (log_events)
                simulation.record_events(true);
            std::size_t events_written = 0;
            simulation.run();
            // Times the tick loop alone, not loading or --output, so the rate is the
            // simulation's.
            const auto started = std::chrono::steady_clock::now();
            const auto first_tick = simulation.ticks();
            for (std::uint64_t i = 0; i < ticks && simulation.running(); ++i) {
                // A tick that throws leaves the log's last records and the simulation's snapshot.
                kinetra_lab::guarded_tick(
                    &run_log, [&simulation](std::ostream &out) { i4sim::store_snapshot(out, simulation); },
                    [&simulation] { simulation.tick(); });
                // The tick just run, which its events carry too (SimulationEvent::tick).
                log.set_time({simulation.ticks(), 0});
                if (log_events) {
                    const auto events = simulation.event_log().events();
                    kinetra::write_events(log, kinetra::LogLevel::info, i4sim::events_category,
                                          events.subspan(events_written), i4sim::log_entry);
                    events_written = events.size();
                }
                if (mover) {
                    const auto snapshot = i4sim::inspect_mover(simulation, *mover);
                    // The command line cannot switch a system off, so the records name none;
                    // the argument keeps the trace's contract (kinetra::systems_off).
                    kinetra_lab::write_inspector_tick(std::cout, simulation.ticks(),
                                                      simulation.fleet().movers[*mover].definition.id,
                                                      &snapshot, simulation.systems_off());
                }
            }
            const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;
            const auto ran = simulation.ticks() - first_tick;
            const auto rate = seconds.count() > 0 ? std::llround(double(ran) / seconds.count()) : 0;
            if (output)
                simulation.dump(*output);
            log.info("i4sim.run", "ended",
                     {{"ticks", simulation.ticks()},
                      {"completed", static_cast<std::uint64_t>(simulation.production().completed())},
                      {"ticks_per_second", static_cast<std::int64_t>(rate)}});
            auto &summary = inspect ? std::cerr : std::cout;
            summary << "i4sim: " << simulation.ticks() << " ticks, " << simulation.production().completed()
                    << " completed products, " << rate << " ticks/s\n";
            return 0;
        }
#ifdef I4SIM_RUNTIME
        // The run's store, made before the window opens, so a refused `--data` opens none.
        const auto store = kinetra_lab::run_store(data);
        // The run's log, before the window, so the runtime's warnings land in it.
        kinetra_lab::RunLog run_log(log_options, "i4sim", seed, std::cerr);
        run_log.log().info(
            "i4sim.run", "configuration",
            {{"mode", "window"},
             {"blueprint", blueprint ? kinetra_lab::utf8_text(blueprint->generic_u8string()) : std::string()},
             {"ups", static_cast<std::uint64_t>(ups)},
             {"running", running},
             {"frames", frames}});
        kinetra::Runtime runtime("i4sim", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        runtime.camera.pixels_per_unit = i4sim::initial_zoom;
        // Alone, the blueprint screen's LAUNCHER, Escape and M show a menu with i4sim as its only
        // entry instead of ending the program; the settings panel's BLUEPRINTS stays in i4sim. A
        // start from that menu opens the bundled blueprints, as the launcher's does. Every start of
        // the run shares one helper memory, as in the launcher. Its store and settings are the
        // run's.
        const launcher::Options options{.seed = seed,
                                        .guide = kinetra_lab::guide_memory(store, "i4sim"),
                                        .store = store,
                                        .log = &run_log.log()};
        run_log.log().info("i4sim.session", "started", {{"seed", seed}});
        launcher::run_alone(runtime, launcher::Variant::i4sim, options,
                            i4sim::create_session(seed, directory, blueprint, running, ups, options.guide),
                            frames);
#else
        throw std::invalid_argument("Headless build requires --blueprint FILE --ticks N");
#endif
    } catch (const std::exception &e) {
        std::cerr << "i4sim: " << e.what() << '\n';
        return 1;
    }
}
