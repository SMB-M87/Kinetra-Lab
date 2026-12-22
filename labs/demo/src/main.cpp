#include "demo/application.h"
#include "demo/control.h"
#include "demo/snapshot.h"
#include "demo/world/inspector.h"
#include "demo/zoom.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/record.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#ifdef DEMO_RUNTIME
#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "launcher/alone.h"

#include <kinetra/runtime/engine.h>
#endif

#include <cstddef>
#include <cstdlib>
#include <filesystem>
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
        kinetra_lab::guarded_tick(
            &run_log,
            [&application, tick](std::ostream &out) {
                demo::store_snapshot(out, application.simulation(), tick);
            },
            [&] { application.advance(step, {}, camera); });
        const auto snapshot = demo::inspect_agent(application.simulation(), home);
        if (present != snapshot.has_value()) {
            present = snapshot.has_value();
            log.info("demo.inspect", *present ? "agent present" : "agent absent", {{"agent", id}});
        }
        kinetra_lab::write_inspector_tick(std::cout, tick + 1, id, snapshot ? &*snapshot : nullptr,
                                          application.systems_off());
    }
}
std::optional<std::filesystem::path> record_path(const std::optional<std::string> &path) {
    if (!path)
        return std::nullopt;
    return kinetra_lab::utf8_path(*path);
}
void control_run(demo::Scenario scenario, std::uint32_t seed, std::uint16_t port, kinetra::Log &log,
                 const std::optional<std::string> &record) {
    demo::ControlledRun run(seed, scenario, &log);
    kinetra::RunRecord header{.kind = std::string(demo::record_kind),
                              .version = demo::record_version,
                              .seed = seed,
                              .config = {{"scenario", std::string(demo::scenario_name(scenario))}}};
    kinetra_lab::control_and_record(run, port, record_path(record), std::move(header), std::cerr);
}
int replay(const kinetra_lab::RecordOptions &options, const kinetra_lab::LogOptions &log_options) {
    const auto record = kinetra_lab::read_record(kinetra_lab::utf8_path(*options.replay), demo::record_kind,
                                                 demo::record_version);
    const auto seed = kinetra_lab::record_seed(record);
    const auto scenario = demo::parse_scenario(kinetra_lab::record_setting(record, "scenario"));
    kinetra_lab::RunLog run_log(log_options, "demo", seed, std::cerr);
    run_log.log().info("demo.run", "configuration",
                       {{"mode", "replay"}, {"scenario", std::string(demo::scenario_label(scenario))}});
    demo::ControlledRun run(seed, scenario, &run_log.log());
    const int code =
        kinetra_lab::replay_and_report(run, record, options.to, record_path(options.record), std::cout);
    run_log.log().info("demo.run", "ended", {{"ticks", run.ticks()}});
    return code;
}

#ifdef DEMO_RUNTIME
constexpr int broken_scene = 2;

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
}

int main(int argc, char **argv) {
    try {
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0;
        std::uint64_t ticks = 0;
        std::optional<std::uint32_t> seed;
        std::optional<std::string> inspect;
        std::optional<std::string> data;
        std::optional<std::string> scene;
        auto scenario = demo::Scenario::terrain;
        bool scenario_given = false;
        kinetra_lab::LogOptions log_options;
        kinetra_lab::ControlOptions control_options;
        kinetra_lab::RecordOptions record_options;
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
            else if (option == "--scenario") {
                scenario = demo::parse_scenario(value);
                scenario_given = true;
            } else if (option == "--data")
                data = std::string(value);
            else if (option == "--scene")
                scene = std::string(value);
            else if (kinetra_lab::log_argument(option, value, log_options) ||
                     kinetra_lab::control_argument(option, value, control_options) ||
                     kinetra_lab::record_argument(option, value, record_options))
                continue;
            else
                throw std::invalid_argument("Usage: kinetra_demo [--seed N] [--scenario "
                                            "terrain|gravity|maze|doorway|corridor|crossing|"
                                            "circle|bottleneck|chaos|fleet|swarm|rally | --scene FILE] "
                                            "[--data DIR|memory] [--frames N | --ticks N --inspect X,Y | "
                                            "--control-port N] " +
                                            std::string(kinetra_lab::record_usage) + ' ' +
                                            std::string(kinetra_lab::log_usage));
        }
        kinetra_lab::check_record_options(record_options, control_options.port.has_value());
        if (record_options.replay) {
            if (inspect || ticks || frames || scene || data || seed || scenario_given)
                throw std::invalid_argument("--replay FILE takes its seed and scenario from the record: it "
                                            "takes only --to, --record, --log and --log-level");
            return replay(record_options, log_options);
        }
        if (control_options.port) {
            if (inspect || ticks || frames || scene || data)
                throw std::invalid_argument(
                    "--control-port runs a --scenario without a window: it takes only "
                    "--seed, --scenario, --record, --log and --log-level");
            const auto chosen = seed ? *seed : std::random_device{}();
            kinetra_lab::RunLog run_log(log_options, "demo", chosen, std::cerr);
            run_log.log().info("demo.run", "configuration",
                               {{"mode", "control"},
                                {"scenario", std::string(demo::scenario_label(scenario))},
                                {"port", *control_options.port}});
            std::cerr << "World seed: " << chosen << '\n';
            control_run(scenario, chosen, *control_options.port, run_log.log(), record_options.record);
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
        std::optional<demo::SceneFile> file;
        if (scene) {
            file = scene_from(*scene);
            if (!file)
                return broken_scene;
        }
        const auto store = kinetra_lab::run_store(data);
        const auto chosen = seed ? *seed : std::random_device{}();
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
        const launcher::Options options{.agents = demo::default_agent_count,
                                        .seed = chosen,
                                        .demo_scenario = static_cast<std::size_t>(scenario),
                                        .guide = kinetra_lab::window_guide_memory(store, "demo"),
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
