#pragma once

#include "kinetra_lab/arguments.h"
#include "kinetra_lab/control.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>
#include <kinetra/view/time_control.h>

#include <concepts>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace kinetra_lab {

struct RecordOptions {
    std::optional<std::string> record{};
    std::optional<std::string> replay{};
    std::optional<std::uint64_t> to{};
};

inline constexpr std::string_view record_usage = "[--record FILE] [--replay FILE [--to TICK]]";

inline bool record_argument(std::string_view option, std::string_view value, RecordOptions &options) {
    if (option == "--record")
        options.record = std::string(value);
    else if (option == "--replay")
        options.replay = std::string(value);
    else if (option == "--to")
        options.to = number_argument<std::uint64_t>(value, "Invalid replay tick: " + std::string(value));
    else
        return false;
    return true;
}

inline std::filesystem::path record_file_path(std::string_view text) {
    const std::u8string utf8(text.begin(), text.end());
    return std::filesystem::absolute(std::filesystem::path(utf8)).lexically_normal();
}

inline std::string record_path_text(const std::filesystem::path &path) {
    const auto units = path.u8string();
    return {units.begin(), units.end()};
}

inline bool same_file(std::string_view one, std::string_view other) {
    const auto first = record_file_path(one);
    const auto second = record_file_path(other);
    if (first == second)
        return true;
    std::error_code error;
    return std::filesystem::equivalent(first, second, error) && !error;
}

inline void check_record_options(const RecordOptions &options, bool controlled) {
    if (options.to && !options.replay)
        throw std::invalid_argument("--to TICK is for --replay FILE");
    if (options.replay && controlled)
        throw std::invalid_argument("--replay runs without --control-port");
    if (options.record && !options.replay && !controlled)
        throw std::invalid_argument("--record FILE records a --control-port run or a --replay FILE");
    if (options.record && options.replay && same_file(*options.record, *options.replay))
        throw std::invalid_argument("--record FILE must not be the --replay FILE");
}

inline kinetra::RunRecord read_record(const std::filesystem::path &path, std::string_view kind,
                                      std::uint32_t version) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot read the run record " + record_path_text(path));
    auto record = kinetra::read_run_record(in, kind);
    if (record.version != version)
        throw std::runtime_error("Run record version " + std::to_string(record.version) + " of " +
                                 std::string(kind) + " is not supported, only " + std::to_string(version));
    return record;
}

inline std::uint32_t record_seed(const kinetra::RunRecord &record) {
    if (record.seed > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("Run record seed " + std::to_string(record.seed) + " is out of range");
    return static_cast<std::uint32_t>(record.seed);
}

inline std::string record_setting(const kinetra::RunRecord &record, std::string_view key) {
    auto value = record.setting(key);
    if (!value)
        throw std::runtime_error("Run record has no config " + std::string(key));
    return std::move(*value);
}

class RecordFile {
  public:
    explicit RecordFile(const std::filesystem::path &path) : out_(path, std::ios::binary | std::ios::trunc) {
        if (!out_)
            throw std::runtime_error("Cannot write the run record " + record_path_text(path));
    }
    RecordFile(const RecordFile &) = delete;
    RecordFile &operator=(const RecordFile &) = delete;

    kinetra::RunRecorder &start(const kinetra::RunRecord &header) {
        recorder_ = std::make_unique<kinetra::RunRecorder>(out_, header);
        return *recorder_;
    }

  private:
    std::ofstream out_;
    std::unique_ptr<kinetra::RunRecorder> recorder_;
};

template <class Run>
concept RecordedRun = requires(Run &run, const Run &state) {
    { run.target() } -> std::same_as<kinetra::ControlTarget>;
    { run.time() } -> std::same_as<kinetra::TimeControl &>;
    run.frame();
    { state.ticks() } -> std::same_as<std::uint64_t>;
    { state.fingerprint() } -> std::same_as<std::uint64_t>;
    { state.quit_flag() } -> std::same_as<const bool &>;
};

template <RecordedRun Run>
kinetra::RunRecord record_header(const Run &run, std::string_view kind, std::uint32_t version,
                                 std::uint64_t seed, std::vector<kinetra::RunSetting> config) {
    kinetra::RunRecord header;
    header.kind = std::string(kind);
    header.version = version;
    header.seed = seed;
    header.config = std::move(config);
    header.start = {run.ticks(), run.fingerprint()};
    return header;
}

template <RecordedRun Run> kinetra::ControlTarget recorded_target(Run &run, kinetra::RunRecorder *recorder) {
    auto target = run.target();
    if (recorder)
        target.executed = [recorder](std::string_view line) { recorder->command(line); };
    return target;
}

template <RecordedRun Run> void recorded_frame(Run &run, kinetra::RunRecorder *recorder) {
    run.frame();
    if (recorder && !run.quit_flag())
        recorder->frame(run.ticks(), run.fingerprint());
}

template <RecordedRun Run>
kinetra::ReplayResult replay_run(Run &run, const kinetra::RunRecord &record, std::optional<std::uint64_t> to,
                                 kinetra::RunRecorder *rerecord) {
    kinetra::ControlInterpreter interpreter(recorded_target(run, rerecord));
    run.time().set_paused(true);
    const kinetra::ReplayTarget target{.interpreter = &interpreter,
                                       .frame = [&](std::uint64_t) { recorded_frame(run, rerecord); },
                                       .tick = [&run] { return run.ticks(); },
                                       .fingerprint = [&run] { return run.fingerprint(); }};
    auto result = kinetra::replay(
        record, target,
        {.to_tick = to.value_or(std::numeric_limits<std::uint64_t>::max()), .stop_at_divergence = !rerecord});
    if (rerecord)
        rerecord->end();
    return result;
}

inline int replay_exit_code(const kinetra::ReplayResult &result, bool rerecorded) {
    return rerecorded || result.passed() ? 0 : 1;
}

template <RecordedRun Run>
void control_and_record(Run &run, std::uint16_t port, const std::optional<std::filesystem::path> &record_path,
                        kinetra::RunRecord header, std::ostream &out) {
    kinetra::ControlSocket socket(port);
    std::optional<RecordFile> file;
    kinetra::RunRecorder *recorder = nullptr;
    if (record_path) {
        file.emplace(*record_path);
        header.start = {run.ticks(), run.fingerprint()};
        recorder = &file->start(header);
    }
    out << "Control port: " << socket.port() << '\n' << std::flush;
    kinetra::ControlInterpreter interpreter(recorded_target(run, recorder));
    run_controlled(socket, interpreter, run.time(), run.quit_flag(), [&] { recorded_frame(run, recorder); });
    if (recorder)
        recorder->end();
}

template <RecordedRun Run>
int replay_and_report(Run &run, const kinetra::RunRecord &record, std::optional<std::uint64_t> to,
                      const std::optional<std::filesystem::path> &rerecord_path, std::ostream &out) {
    std::optional<RecordFile> file;
    kinetra::RunRecorder *rerecord = nullptr;
    if (rerecord_path) {
        file.emplace(*rerecord_path);
        rerecord = &file->start(record_header(run, record.kind, record.version, record.seed, record.config));
    }
    const auto result = replay_run(run, record, to, rerecord);
    out << kinetra::to_json_line(result) << '\n';
    return replay_exit_code(result, rerecord != nullptr);
}

}
