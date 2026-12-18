#pragma once

#include <kinetra/simulation/log.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// The run log of a Lab program (SMB-M87/Kinetra#402): the `--log` and `--log-level` options,
/// read the same way by every executable, and the file of one run. The log itself, its levels,
/// categories and sinks are Kinetra's (`kinetra/simulation/log.h`); the options, the file's
/// name and its folder are Lab's.
namespace kinetra_lab {

/// What `--log` and `--log-level` asked for.
struct LogOptions {
    /// `--log DIR`: the folder that gets the run's file of JSON lines; none writes no file.
    std::optional<std::filesystem::path> folder{};
    /// Each `--log-level`, in the order given: an empty category is the default level.
    std::vector<std::pair<std::string, kinetra::LogLevel>> levels{};
};

/// The options in a program's usage line.
inline constexpr std::string_view log_usage = "[--log DIR|data] [--log-level [CATEGORY=]LEVEL]";

/// The `--log` value that names the data folder's `logs` folder instead of a folder of that name
/// (`./data` names that one).
inline constexpr std::string_view log_in_data_folder = "data";

/// The window size a Lab program passes to kinetra::Runtime with its log, which the constructor
/// takes after the size: the runtime's own default.
inline constexpr int window_width = 1280;
inline constexpr int window_height = 800;

/// Reads `value` into `options` when `option` is `--log` or `--log-level`, and returns whether
/// it was one of them. `--log DIR` takes a folder, made when the run starts, or `data` for
/// `<data folder>/logs` (the default data_folder(), not a `--data DIR`, which the option does
/// not see); `--log-level` takes `LEVEL` for the default or
/// `CATEGORY=LEVEL`, a level of kinetra::parse_log_level(). Throws std::invalid_argument for an
/// unknown level or a malformed category, so a typo stops the program before it starts.
bool log_argument(std::string_view option, std::string_view value, LogOptions &options);

/// The name of a run's file: `<lab>-<seed>-<YYYYMMDD-HHMMSS>.jsonl`, `time` in UTC to the
/// second (time_stamp()), so the files of one folder sort by lab, seed and start.
std::string log_file_name(std::string_view lab, std::uint32_t seed,
                          std::chrono::system_clock::time_point time);

/// The log of one run, which the program owns and passes down by reference: never global.
///
/// Writes warnings and errors as readable lines to `errors` (the standard error, as
/// kinetra::Runtime's own log does), those that the levels let through: `--log-level error`
/// or `off` on a category silences its warnings there too. With a folder in the options it also writes every
/// record its levels let through, at any level, as JSON lines to a new file in that folder (log_file_name(),
/// with `-2`, `-3`, ... before `.jsonl` when the name is taken). The levels are the options' (`info` by
/// default), so a log without a folder costs one comparison per record below `warn`. Writes `<lab>.run`
/// `started` with the seed and the file at once; the program then writes its configuration and its events in
/// categories `<lab>.<topic>`.
class RunLog {
  public:
    /// Throws std::runtime_error when the folder cannot be made or the file not opened,
    /// std::invalid_argument for an empty `lab`.
    RunLog(const LogOptions &options, std::string_view lab, std::uint32_t seed, std::ostream &errors);
    RunLog(const RunLog &) = delete;
    RunLog &operator=(const RunLog &) = delete;
    RunLog(RunLog &&) = delete;
    RunLog &operator=(RunLog &&) = delete;
    ~RunLog() = default;

    kinetra::Log &log() { return log_; }
    /// The run's file, or none without a folder.
    const std::optional<std::filesystem::path> &file() const { return file_; }

  private:
    // Declared before the log, so the log and its sinks go first.
    std::unique_ptr<std::ofstream> stream_;
    std::optional<std::filesystem::path> file_;
    kinetra::Log log_;
};

} // namespace kinetra_lab
