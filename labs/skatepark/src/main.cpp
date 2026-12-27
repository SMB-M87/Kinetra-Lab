#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"
#include "kinetra_lab/record.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#include "skatepark/control.h"
#include "skatepark/park.h"
#ifdef SKATEPARK_RUNTIME
#include "launcher/alone.h"
#include "skatepark/presentation/session.h"

#include <kinetra/runtime/engine.h>
#endif

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

constexpr int most_riders = 16;

void print_parts(const skatepark::Park &park) {
    for (const auto &part : park) {
        std::cout << skatepark::name(part.kind) << ": " << skatepark::name(part.surface) << ", at "
                  << part.place.x << ' ' << part.place.y << ' ' << part.base << ", turn " << part.turn;
        for (const auto &limit : skatepark::size_limits(part.kind))
            std::cout << ", " << skatepark::name(limit.size) << ' ' << part.sizes[limit.size];
        std::cout << '\n';
    }
    std::cout << "Parts: " << park.size() << '\n';
}

std::optional<std::filesystem::path> record_path(const std::optional<std::string> &path) {
    if (!path)
        return std::nullopt;
    return kinetra_lab::utf8_path(*path);
}

int replay(const skatepark::Park &park, const kinetra_lab::RecordOptions &options,
           const kinetra_lab::LogOptions &log_options) {
    const auto record = kinetra_lab::read_record(kinetra_lab::utf8_path(*options.replay),
                                                 skatepark::record_kind, skatepark::record_version);
    kinetra_lab::RunLog run_log(log_options, "skatepark", 0, std::cerr);
    run_log.log().info("skatepark.run", "configuration", {{"mode", "replay"}, {"parts", park.size()}});
    skatepark::ControlledRun run(park, skatepark::reference_start(), &run_log.log());
    const int code =
        kinetra_lab::replay_and_report(run, record, options.to, record_path(options.record), std::cout);
    run_log.log().info("skatepark.run", "ended", {{"ticks", run.ticks()}});
    return code;
}

void control(const skatepark::Park &park, std::uint16_t port, const std::optional<std::string> &record,
             const kinetra_lab::LogOptions &log_options) {
    kinetra_lab::RunLog run_log(log_options, "skatepark", 0, std::cerr);
    run_log.log().info("skatepark.run", "configuration",
                       {{"mode", "control"}, {"parts", park.size()}, {"port", port}});
    skatepark::ControlledRun run(park, skatepark::reference_start(), &run_log.log());
    kinetra_lab::control_and_record(
        run, port, record_path(record),
        kinetra_lab::record_header(run, skatepark::record_kind, skatepark::record_version, 0, {}), std::cerr);
    run_log.log().info("skatepark.run", "ended", {{"ticks", run.ticks()}});
}

}

int main(int argc, char **argv) {
    try {
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0, riders = 0;
        bool parts = false, watch = false, by_frame_time = false;
        std::optional<std::string> data;
        kinetra_lab::ControlOptions control_options;
        kinetra_lab::RecordOptions record_options;
        kinetra_lab::LogOptions log_options;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--parts")
                parts = true;
            else if (option == "--watch")
                watch = true;
            else if (option == "--frames" && i + 1 < arguments.size())
                frames = kinetra_lab::number_argument<int>(arguments[++i], "Invalid frame count", 1);
            else if (option == "--riders" && i + 1 < arguments.size() && arguments[i + 1] == "auto") {
                by_frame_time = true;
                ++i;
            } else if (option == "--riders" && i + 1 < arguments.size())
                riders = kinetra_lab::number_argument<int>(arguments[++i], "Invalid number of riders", 1,
                                                           most_riders);
            else if (option == "--data" && i + 1 < arguments.size()) {
                data = arguments[++i];
            } else if (i + 1 < arguments.size() &&
                       (kinetra_lab::log_argument(option, arguments[i + 1], log_options) ||
                        kinetra_lab::control_argument(option, arguments[i + 1], control_options) ||
                        kinetra_lab::record_argument(option, arguments[i + 1], record_options)))
                ++i;
            else
                throw std::invalid_argument(
                    "Usage: kinetra_skatepark [--parts | [--riders N|auto | --watch [--riders auto]] "
                    "[--frames N]] [--data DIR|memory] " +
                    std::string(kinetra_lab::control_usage) + ' ' + std::string(kinetra_lab::record_usage) +
                    ' ' + std::string(kinetra_lab::log_usage));
        }
        if (parts && (frames || watch || riders || by_frame_time))
            throw std::invalid_argument(
                "--parts prints without a window: it takes no --frames, no --watch and no --riders");
        if (watch && riders)
            throw std::invalid_argument("--watch brings its own riders: it takes no --riders but auto");
        const bool headless = control_options.port || record_options.replay;
        kinetra_lab::check_record_options(record_options, control_options.port.has_value());
        if (headless && (parts || frames || watch || riders || by_frame_time || data))
            throw std::invalid_argument("--control-port and --replay run without a window: they take no "
                                        "--parts, --frames, --watch, --riders or --data");
        const auto park = skatepark::reference_park();
        if (record_options.replay)
            return replay(park, record_options, log_options);
        if (control_options.port) {
            control(park, *control_options.port, record_options.record, log_options);
            return 0;
        }
        if (parts) {
            print_parts(park);
            return 0;
        }
#ifdef SKATEPARK_RUNTIME
        kinetra_lab::RunLog run_log(log_options, "skatepark", 0, std::cerr);
        run_log.log().info("skatepark.run", "configuration",
                           {{"mode", "window"},
                            {"parts", park.size()},
                            {"frames", frames},
                            {"watch", watch},
                            {"riders", riders},
                            {"riders_by_frame_time", by_frame_time}});
        kinetra::Runtime runtime("Skatepark", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        const auto store = kinetra_lab::run_store(data);
        const launcher::Options options{.guide = kinetra_lab::window_guide_memory(store, "skatepark"),
                                        .store = store,
                                        .log = &run_log.log()};
        auto session = skatepark::create_session(park, skatepark::reference_start(), options.guide,
                                                 static_cast<std::size_t>(riders));
        if (by_frame_time)
            session->watch_by_frame_time();
        if (watch)
            session->open_watch();
        launcher::run_alone(runtime, launcher::Variant::skatepark, options, std::move(session), frames);
        run_log.log().info("skatepark.run", "ended", {});
#else
        throw std::invalid_argument("This build has no window: run --parts, --control-port or --replay");
#endif
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
