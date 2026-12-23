#include "i4sim/blueprint/scenario.h"
#include "i4sim/control.h"
#include "i4sim/network/mqtt_link.h"
#include "i4sim/network/pace.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/inspector.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/record.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#ifdef I4SIM_RUNTIME
#include "i4sim/presentation/session.h"
#include "launcher/alone.h"
#endif
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
std::uint64_t argument(const std::string &text, std::uint64_t maximum) {
    const auto value = kinetra_lab::number_argument<std::uint64_t>(text, "Invalid numeric argument");
    if (value > maximum)
        throw std::invalid_argument("Argument outside supported range");
    return value;
}
void write_summary(const std::filesystem::path &folder, const std::string &text) {
    const auto refused = "Cannot write simulation summary: " + kinetra_lab::utf8_text(folder.u8string());
    bool written = false;
    try {
        written = kinetra_lab::FolderStore(folder).write("summary.json", text);
    } catch (const std::exception &error) {
        throw std::runtime_error(refused + " (" + error.what() + ")");
    }
    if (!written)
        throw std::runtime_error(refused);
}

std::optional<std::filesystem::path> record_path(const std::optional<std::string> &path) {
    if (!path)
        return std::nullopt;
    return kinetra_lab::utf8_path(*path);
}
std::optional<i4sim::network::MqttSettings> mqtt_settings(const std::optional<std::string> &address,
                                                          const std::optional<std::string> &name) {
    if (!address) {
        if (name)
            throw std::invalid_argument("--mqtt-name NAME is for --mqtt ADDRESS");
        return std::nullopt;
    }
    return i4sim::network::mqtt_settings(*address,
                                         name.value_or(std::string(i4sim::network::default_mqtt_name)));
}
std::chrono::steady_clock::duration real_time(std::uint64_t ticks, unsigned ups) {
    return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(double(ticks) / ups));
}
std::atomic<int> interrupted{0};
static_assert(std::atomic<int>::is_always_lock_free);

extern "C" void interrupt(int signal) {
    int none = 0;
    const bool first = interrupted.compare_exchange_strong(none, signal);
    std::signal(signal, first ? interrupt : SIG_DFL);
}

void leave_when_interrupted() {
    std::signal(SIGINT, interrupt);
    std::signal(SIGTERM, interrupt);
}

int exit_code() {
    constexpr int ended_by_signal = 128;
    return interrupted ? ended_by_signal + interrupted : 0;
}

class ShownRun : public i4sim::ControlledRun {
  public:
    ShownRun(const std::filesystem::path &blueprint, std::uint32_t seed, unsigned ups, kinetra::Log *log,
             std::optional<i4sim::network::MqttLink> &link)
        : ControlledRun(blueprint, seed, ups, log), link_(link), pace_(real_time(1, ups)) {}

    void frame() {
        if (interrupted)
            return target().quit();
        const bool runs = !time().paused() || time().step_pending();
        ControlledRun::frame();
        if (!link_ || quit())
            return;
        const auto due = pace_.after_frame(std::chrono::steady_clock::now(), runs);
        link_->update_until(due, &controller().simulation());
    }

  private:
    std::optional<i4sim::network::MqttLink> &link_;
    i4sim::network::Pace pace_;
};
int replay(const kinetra_lab::RecordOptions &options, const kinetra_lab::LogOptions &log_options) {
    const auto record = kinetra_lab::read_record(kinetra_lab::utf8_path(*options.replay), i4sim::record_kind,
                                                 i4sim::record_version);
    const auto seed = kinetra_lab::record_seed(record);
    const auto blueprint = kinetra_lab::utf8_path(kinetra_lab::record_setting(record, "blueprint"));
    const auto ups = static_cast<unsigned>(
        argument(kinetra_lab::record_setting(record, "ups"), i4sim::most_updates_per_second));
    if (ups == 0)
        throw std::invalid_argument("Run record ups must be in 1.." +
                                    std::to_string(i4sim::most_updates_per_second));
    kinetra_lab::RunLog run_log(log_options, "i4sim", seed, std::cerr);
    run_log.log().info("i4sim.run", "configuration",
                       {{"mode", "replay"},
                        {"blueprint", kinetra_lab::utf8_text(blueprint.generic_u8string())},
                        {"ups", static_cast<std::uint64_t>(ups)}});
    if (blueprint.is_relative() && !std::filesystem::exists(blueprint))
        throw std::runtime_error("Run record blueprint " +
                                 kinetra_lab::utf8_text(blueprint.generic_u8string()) +
                                 " is not found from " +
                                 kinetra_lab::utf8_text(std::filesystem::current_path().generic_u8string()) +
                                 ": a relative blueprint is read from the directory the run was recorded in");
    i4sim::ControlledRun run(blueprint, seed, ups, &run_log.log());
    const int code =
        kinetra_lab::replay_and_report(run, record, options.to, record_path(options.record), std::cout);
    run_log.log().info("i4sim.run", "ended", {{"ticks", run.ticks()}});
    return code;
}
}
int main(int argc, char **argv) {
    try {
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        std::optional<std::filesystem::path> blueprint, output;
        std::optional<std::string> inspect;
        auto directory = i4sim::default_blueprint_directory();
        std::uint64_t ticks = 0;
        std::uint32_t seed = 42;
        [[maybe_unused]] int frames = 0;
        unsigned ups = 200;
        [[maybe_unused]] bool running = false;
        [[maybe_unused]] std::optional<std::string> data;
        kinetra_lab::LogOptions log_options;
        kinetra_lab::ControlOptions control_options;
        kinetra_lab::RecordOptions record_options;
        std::optional<std::string> mqtt_address, mqtt_name;
        bool windowed_option = false;
        bool run_option = false;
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
            else if (option == "--seed") {
                seed = std::uint32_t(argument(value, UINT32_MAX));
                run_option = true;
            } else if (option == "--frames") {
                frames = int(argument(value, 100000));
                windowed_option = true;
            } else if (option == "--data") {
                data = value;
                windowed_option = true;
            } else if (option == "--ticks")
                ticks = argument(value, 100000000);
            else if (option == "--ups") {
                ups = unsigned(argument(value, i4sim::most_updates_per_second));
                run_option = true;
            } else if (option == "--mqtt")
                mqtt_address = value;
            else if (option == "--mqtt-name")
                mqtt_name = value;
            else if (!kinetra_lab::log_argument(option, value, log_options) &&
                     !kinetra_lab::control_argument(option, value, control_options) &&
                     !kinetra_lab::record_argument(option, value, record_options))
                throw std::invalid_argument(
                    "Usage: kinetra_i4sim [--blueprint FILE] [--blueprints DIR] [--ticks N] [--output DIR] "
                    "[--seed N] [--frames N] [--run] [--ups N] [--inspect MOVER_ID_OR_INDEX] "
                    "[--data DIR|memory] [--control-port N] [--mqtt ADDRESS[:PORT] [--mqtt-name NAME]] " +
                    std::string(kinetra_lab::record_usage) + ' ' + std::string(kinetra_lab::log_usage));
        }
        kinetra_lab::check_record_options(record_options, control_options.port.has_value());
        if (record_options.replay) {
            if (blueprint || ticks || inspect || output || windowed_option || run_option || mqtt_address ||
                mqtt_name)
                throw std::invalid_argument(
                    "--replay FILE takes its blueprint, seed and ups from the record: it "
                    "takes only --to, --record, --log and --log-level");
            return replay(record_options, log_options);
        }
        const auto mqtt = mqtt_settings(mqtt_address, mqtt_name);
        std::optional<i4sim::network::MqttLink> link;
        const auto open_link = [&](kinetra::Log &log) {
            if (mqtt)
                link.emplace(*mqtt, &log);
        };
        if (ups == 0)
            throw std::invalid_argument("UPS must be in 1.." +
                                        std::to_string(i4sim::most_updates_per_second));
        if (control_options.port) {
            if (!blueprint || ticks || inspect || output || windowed_option)
                throw std::invalid_argument(
                    "--control-port runs a --blueprint FILE without a window: it takes "
                    "only --seed, --ups, --record, --mqtt, --mqtt-name, --log and --log-level");
            kinetra_lab::RunLog run_log(log_options, "i4sim", seed, std::cerr);
            run_log.log().info("i4sim.run", "configuration",
                               {{"mode", "control"},
                                {"blueprint", kinetra_lab::utf8_text(blueprint->generic_u8string())},
                                {"ups", static_cast<std::uint64_t>(ups)},
                                {"port", *control_options.port}});
            open_link(run_log.log());
            if (link)
                leave_when_interrupted();
            ShownRun run(*blueprint, seed, ups, &run_log.log(), link);
            kinetra::RunRecord header{
                .kind = std::string(i4sim::record_kind),
                .version = i4sim::record_version,
                .seed = seed,
                .config = {{"blueprint", kinetra_lab::utf8_text(blueprint->generic_u8string())},
                           {"ups", std::to_string(ups)}}};
            kinetra_lab::control_and_record(run, *control_options.port, record_path(record_options.record),
                                            std::move(header), std::cerr);
            if (link)
                link->leave(run.controller().loaded() ? &run.controller().simulation() : nullptr);
            run_log.log().info("i4sim.run", "ended", {{"ticks", run.ticks()}});
            return exit_code();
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
            open_link(log);
            i4sim::Simulation simulation(i4sim::load_blueprint(*blueprint), seed);
            if (const auto scenario = i4sim::load_scenario(*blueprint))
                i4sim::apply_scenario(*scenario, simulation);
            simulation.updates_per_second(ups);
            std::optional<std::size_t> mover;
            if (inspect)
                mover = i4sim::inspected_mover(simulation, *inspect);
            const bool log_events = log.enabled(i4sim::events_category, kinetra::LogLevel::info);
            if (log_events)
                simulation.record_events(true);
            std::size_t events_written = 0;
            simulation.run();
            const auto started = std::chrono::steady_clock::now();
            const auto first_tick = simulation.ticks();
            i4sim::network::Pace pace(real_time(1, ups));
            if (link)
                leave_when_interrupted();
            for (std::uint64_t i = 0; i < ticks && simulation.running() && !interrupted; ++i) {
                kinetra_lab::guarded_tick(
                    &run_log, [&simulation](std::ostream &out) { i4sim::store_snapshot(out, simulation); },
                    [&simulation] { simulation.tick(); });
                log.set_time({simulation.ticks(), 0});
                if (log_events) {
                    const auto events = simulation.event_log().events();
                    kinetra::write_events(log, kinetra::LogLevel::info, i4sim::events_category,
                                          events.subspan(events_written), i4sim::log_entry);
                    events_written = events.size();
                }
                if (mover) {
                    const auto snapshot = i4sim::inspect_mover(simulation, *mover);
                    kinetra_lab::write_inspector_tick(std::cout, simulation.ticks(),
                                                      simulation.fleet().movers[*mover].definition.id,
                                                      &snapshot, simulation.systems_off());
                }
                if (link)
                    link->update_until(pace.after_frame(std::chrono::steady_clock::now(), true), &simulation);
            }
            const int code = exit_code();
            const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;
            if (link)
                link->leave(&simulation);
            const auto ran = simulation.ticks() - first_tick;
            const auto rate = seconds.count() > 0 ? std::llround(double(ran) / seconds.count()) : 0;
            if (output && code == 0)
                write_summary(*output, simulation.summary());
            log.info("i4sim.run", "ended",
                     {{"ticks", simulation.ticks()},
                      {"completed", static_cast<std::uint64_t>(simulation.production().completed())},
                      {"ticks_per_second", static_cast<std::int64_t>(rate)}});
            auto &summary = inspect ? std::cerr : std::cout;
            summary << "i4sim: " << simulation.ticks() << " ticks, " << simulation.production().completed()
                    << " completed products, " << rate << " ticks/s\n";
            return code;
        }
#ifdef I4SIM_RUNTIME
        const auto store = kinetra_lab::run_store(data);
        kinetra_lab::RunLog run_log(log_options, "i4sim", seed, std::cerr);
        run_log.log().info(
            "i4sim.run", "configuration",
            {{"mode", "window"},
             {"blueprint", blueprint ? kinetra_lab::utf8_text(blueprint->generic_u8string()) : std::string()},
             {"ups", static_cast<std::uint64_t>(ups)},
             {"running", running},
             {"frames", frames}});
        open_link(run_log.log());
        i4sim::SimulationObserver observer;
        if (link)
            observer = [&link](const i4sim::Simulation *simulation) { link->update(simulation); };
        kinetra::Runtime runtime("i4sim", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        runtime.camera.pixels_per_unit = i4sim::initial_zoom;
        const launcher::Options options{.seed = seed,
                                        .guide = kinetra_lab::window_guide_memory(store, "i4sim"),
                                        .store = store,
                                        .log = &run_log.log(),
                                        .i4sim_observer = observer};
        run_log.log().info("i4sim.session", "started", {{"seed", seed}});
        launcher::run_alone(
            runtime, launcher::Variant::i4sim, options,
            i4sim::create_session(seed, directory, blueprint, running, ups, options.guide, observer), frames);
        if (link)
            link->leave();
#else
        throw std::invalid_argument("Headless build requires --blueprint FILE --ticks N");
#endif
    } catch (const std::exception &e) {
        std::cerr << "i4sim: " << e.what() << '\n';
        return 1;
    }
}
