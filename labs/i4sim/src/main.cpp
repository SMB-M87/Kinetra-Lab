#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/inspector.h"
#include "i4sim/simulation/simulation.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/inspector_trace.h"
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
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--run") {
                running = true;
                continue;
            }
            if (i + 1 >= arguments.size())
                throw std::invalid_argument("Missing argument for " + option);
            const std::string &value = arguments[++i];
            if (option == "--blueprint")
                blueprint = kinetra_lab::utf8_path(value);
            else if (option == "--blueprints")
                directory = kinetra_lab::utf8_path(value);
            else if (option == "--output")
                output = kinetra_lab::utf8_path(value);
            else if (option == "--inspect")
                inspect = value;
            else if (option == "--seed")
                seed = std::uint32_t(argument(value, UINT32_MAX));
            else if (option == "--frames")
                frames = int(argument(value, 100000));
            else if (option == "--data")
                data = value;
            else if (option == "--ticks")
                ticks = argument(value, 100000000);
            else if (option == "--ups")
                ups = unsigned(argument(value, i4sim::most_updates_per_second));
            else
                throw std::invalid_argument(
                    "Usage: kinetra_i4sim [--blueprint FILE] [--blueprints DIR] [--ticks N] [--output DIR] "
                    "[--seed N] [--frames N] [--run] [--ups N] [--inspect MOVER_ID_OR_INDEX] "
                    "[--data DIR|memory]");
        }
        if (ups == 0)
            throw std::invalid_argument("UPS must be in 1.." +
                                        std::to_string(i4sim::most_updates_per_second));
        if (inspect && !ticks)
            throw std::invalid_argument("--inspect requires --blueprint FILE --ticks N");
        if (ticks) {
            if (!blueprint)
                throw std::invalid_argument("--ticks requires --blueprint FILE");
            i4sim::Simulation simulation(i4sim::load_blueprint(*blueprint), seed);
            if (const auto scenario = i4sim::load_scenario(*blueprint))
                i4sim::apply_scenario(*scenario, simulation);
            simulation.updates_per_second(ups);
            std::optional<std::size_t> mover;
            if (inspect) {
                const auto &movers = simulation.fleet().movers;
                const auto found = std::find_if(movers.begin(), movers.end(),
                                                [&](const auto &m) { return m.definition.id == *inspect; });
                if (found != movers.end()) {
                    mover = static_cast<std::size_t>(found - movers.begin());
                } else if (!inspect->empty() &&
                           std::ranges::all_of(*inspect, [](char c) { return c >= '0' && c <= '9'; })) {
                    const auto index = argument(*inspect, movers.size());
                    if (index >= movers.size())
                        throw std::invalid_argument("Unknown mover index: " + *inspect);
                    mover = static_cast<std::size_t>(index);
                } else {
                    throw std::invalid_argument("Unknown mover ID: " + *inspect);
                }
            }
            simulation.run();
            // Times the tick loop alone, not loading or --output, so the rate is the
            // simulation's.
            const auto started = std::chrono::steady_clock::now();
            const auto first_tick = simulation.ticks();
            for (std::uint64_t i = 0; i < ticks && simulation.running(); ++i) {
                simulation.tick();
                if (mover) {
                    const auto snapshot = i4sim::inspect_mover(simulation, *mover);
                    // The command line cannot switch a system off, so the records name none;
                    // the argument keeps the trace's contract (kinetra_lab::systems_off).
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
            auto &summary = inspect ? std::cerr : std::cout;
            summary << "i4sim: " << simulation.ticks() << " ticks, " << simulation.production().completed()
                    << " completed products, " << rate << " ticks/s\n";
            return 0;
        }
#ifdef I4SIM_RUNTIME
        // The run's store, made before the window opens, so a refused `--data` opens none.
        const auto store = kinetra_lab::run_store(data);
        kinetra::Runtime runtime("i4sim");
        runtime.camera.pixels_per_unit = i4sim::initial_zoom;
        // Alone, the blueprint screen's LAUNCHER, Escape and M show a menu with i4sim as its only
        // entry instead of ending the program; the settings panel's BLUEPRINTS stays in i4sim. A
        // start from that menu opens the bundled blueprints, as the launcher's does. Every start of
        // the run shares one helper memory, as in the launcher: a skipped tour stays skipped. Its
        // store and settings are the run's.
        const launcher::Options options{
            .seed = seed, .guide = kinetra_lab::guide_memory(store, "i4sim"), .store = store};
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
