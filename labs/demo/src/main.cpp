#include "demo/application.h"
#include "demo/control.h"
#include "demo/snapshot.h"
#include "demo/world/inspector.h"
#include "demo/zoom.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
// Without the runtime (the `headless` preset), Demo runs only without a window: `--inspect`
// and `--control-port`.
#ifdef DEMO_RUNTIME
#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "launcher/alone.h"

#include <kinetra/runtime/engine.h>
#endif

#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace {
void trace_agent(demo::Scenario scenario, std::uint32_t seed, std::uint64_t ticks,
                 const std::string &coordinates, kinetra_lab::RunLog &run_log) {
    const auto home = demo::inspected_home(coordinates);
    kinetra::Log &log = run_log.log();
    demo::Application application(demo::default_agent_count, seed, scenario);
    kinetra::Camera2D camera;
    camera.pixels_per_unit = demo::initial_zoom;
    const auto id = "AGENT " + coordinates;
    const double step = demo::tick_seconds;
    std::optional<bool> present;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        log.set_time({tick + 1, 0});
        // A tick that throws leaves the log's last records and the snapshot as the throw left it.
        kinetra_lab::guarded_tick(
            &run_log,
            [&application, tick](std::ostream &out) {
                demo::store_snapshot(out, application.simulation(), tick);
            },
            [&] { application.advance(step, {}, camera); });
        const auto snapshot = demo::inspect_agent(application.simulation(), home);
        // Whether the agent is there at the first tick, then its coming and going, once each time.
        if (present != snapshot.has_value()) {
            present = snapshot.has_value();
            log.info("demo.inspect", *present ? "agent present" : "agent absent", {{"agent", id}});
        }
        kinetra_lab::write_inspector_tick(std::cout, tick + 1, id, snapshot ? &*snapshot : nullptr,
                                          application.systems_off());
    }
}
/// A run of `scenario` without a window that the agent channel drives on `port` until `quit`.
void control_run(demo::Scenario scenario, std::uint32_t seed, std::uint16_t port, kinetra::Log &log) {
    demo::ControlledRun run(seed, scenario, &log);
    kinetra::ControlInterpreter interpreter(run.target());
    kinetra_lab::run_controlled(
        port, interpreter, run.application().time(), run.quit_flag(), [&] { run.frame(); }, std::cerr);
}

#ifdef DEMO_RUNTIME
/// The exit code of a scene file that cannot be read or has problems.
constexpr int broken_scene = 2;

/// Reads the scene file at `path`, or prints why it cannot play and returns none.
std::optional<demo::SceneFile> scene_from(const std::string &path) {
    std::ifstream in(kinetra_lab::utf8_path(path), std::ios::binary);
    std::ostringstream text;
    if (in)
        text << in.rdbuf();
    if (!in) {
        std::cerr << "Demo: Cannot read the scene file " << path << '\n';
        return std::nullopt;
    }
    auto file = demo::read_scene(text.str());
    if (file.playable())
        return file;
    std::cerr << "Demo: " << path << " has " << file.problems.size()
              << (file.problems.size() == 1 ? " problem:\n" : " problems:\n");
    for (const auto &problem : file.problems)
        std::cerr << "  " << kinetra_lab::describe(problem) << '\n';
    return std::nullopt;
}
#endif
} // namespace

int main(int argc, char **argv) {
    try {
        // UTF-8 on every platform: the narrow argv holds the code page on Windows (#925).
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0;
        std::uint64_t ticks = 0;
        std::optional<std::uint32_t> seed;
        std::optional<std::string> inspect;
        std::optional<std::string> data;
        std::optional<std::string> scene;
        auto scenario = demo::Scenario::terrain;
        kinetra_lab::LogOptions log_options;
        kinetra_lab::ControlOptions control_options;
        using kinetra_lab::inspector_argument;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string_view option = arguments[i];
            if (i + 1 >= arguments.size())
                throw std::invalid_argument("Missing argument for " + std::string(option));
            const std::string_view value = arguments[++i];
            if (option == "--frames")
                frames = kinetra_lab::number_argument<int>(value, "Invalid frame limit", 1, 100000);
            else if (option == "--seed")
                seed = inspector_argument<std::uint32_t>(value);
            else if (option == "--ticks")
                ticks = inspector_argument<std::uint64_t>(value);
            else if (option == "--inspect")
                inspect = value;
            else if (option == "--scenario")
                scenario = demo::parse_scenario(value);
            else if (option == "--data")
                data = std::string(value);
            else if (option == "--scene")
                scene = std::string(value);
            else if (kinetra_lab::log_argument(option, value, log_options) ||
                     kinetra_lab::control_argument(option, value, control_options))
                continue;
            else
                throw std::invalid_argument("Usage: kinetra_demo [--seed N] [--scenario "
                                            "terrain|gravity|maze|doorway|corridor|crossing|"
                                            "circle|bottleneck|chaos|fleet|swarm|rally | --scene FILE] "
                                            "[--data DIR|memory] [--frames N | --ticks N --inspect X,Y | "
                                            "--control-port N] " +
                                            std::string(kinetra_lab::log_usage));
        }
        if (control_options.port) {
            if (inspect || ticks || frames || scene || data)
                throw std::invalid_argument(
                    "--control-port runs a --scenario without a window: it takes only "
                    "--seed, --scenario, --log and --log-level");
            const auto chosen = seed ? *seed : std::random_device{}();
            kinetra_lab::RunLog run_log(log_options, "demo", chosen, std::cerr);
            run_log.log().info("demo.run", "configuration",
                               {{"mode", "control"},
                                {"scenario", std::string(demo::scenario_label(scenario))},
                                {"port", *control_options.port}});
            std::cerr << "World seed: " << chosen << '\n';
            control_run(scenario, chosen, *control_options.port, run_log.log());
            run_log.log().info("demo.run", "ended", {});
            return 0;
        }
#ifndef DEMO_RUNTIME
        if (!inspect && !ticks)
            throw std::invalid_argument("This build has no window: run --seed N --ticks N --inspect X,Y, or "
                                        "--control-port N");
#endif
        if (scene && (inspect || ticks))
            throw std::invalid_argument("--inspect runs a --scenario, not a --scene file");
        if (inspect || ticks) {
            if (!inspect || ticks == 0 || !seed || frames)
                throw std::invalid_argument(
                    "--inspect X,Y requires --seed N and positive --ticks N instead of --frames");
            kinetra_lab::RunLog run_log(log_options, "demo", *seed, std::cerr);
            run_log.log().info("demo.run", "configuration",
                               {{"mode", "inspect"},
                                {"scenario", std::string(demo::scenario_label(scenario))},
                                {"ticks", ticks},
                                {"agent", *inspect}});
            trace_agent(scenario, *seed, ticks, *inspect, run_log);
            run_log.log().info("demo.run", "ended", {{"ticks", ticks}});
            return 0;
        }
#ifdef DEMO_RUNTIME
        // A scene file is read before anything opens, so a broken one stops here with every problem.
        std::optional<demo::SceneFile> file;
        if (scene) {
            file = scene_from(*scene);
            if (!file)
                return broken_scene;
        }
        // The run's store, made before the window opens, so a refused `--data` opens none.
        const auto store = kinetra_lab::run_store(data);
        const auto chosen = seed ? *seed : std::random_device{}();
        // The run's log, before the window, so the runtime's warnings land in it.
        kinetra_lab::RunLog run_log(log_options, "demo", chosen, std::cerr);
        run_log.log().info("demo.run", "configuration",
                           {{"mode", "window"},
                            {"scenario", file ? std::string() : std::string(demo::scenario_label(scenario))},
                            {"scene", scene.value_or(std::string())},
                            {"frames", frames}});
        kinetra::Runtime runtime("Demo", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        runtime.camera.pixels_per_unit = demo::initial_zoom;
        std::cout << "World seed: " << chosen << '\n';
        // Alone, SCENARIOS opens Demo's own page instead of ending the program. Every start of
        // the run shares one helper memory, as in the launcher, with the run's store and settings.
        const launcher::Options options{.agents = demo::default_agent_count,
                                        .seed = chosen,
                                        .demo_scenario = static_cast<std::size_t>(scenario),
                                        .guide = kinetra_lab::guide_memory(store, "demo"),
                                        .store = store,
                                        .log = &run_log.log()};
        auto session = file
                           ? demo::create_session(chosen, file->layout, file->name, options.guide)
                           : demo::create_session(demo::default_agent_count, chosen, scenario, options.guide);
        run_log.log().info(
            "demo.session", "started",
            {{"name", file ? file->name : std::string(demo::scenario_label(scenario))}, {"seed", chosen}});
        launcher::run_alone(runtime, launcher::Variant::demo, options, std::move(session), frames);
#endif
    } catch (const std::exception &error) {
        std::cerr << "Demo: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
