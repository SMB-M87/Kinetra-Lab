#pragma once

#include <kinetra/simulation/log.h>
#include <kinetra/simulation/snapshot.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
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

/// The records a RunLog keeps in memory for a fault (RunLog::write_fault()).
inline constexpr std::size_t fault_records = 1000;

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
///
/// It also keeps the last fault_records records its levels let through in a ring, which
/// write_fault() leaves behind with a snapshot of the state when a tick throws (SMB-M87/Kinetra#426).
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
    /// The last fault_records records the levels let through, oldest first.
    const kinetra::RingLogSink &ring() const { return *ring_; }

    /// Writes what a tick that threw leaves behind, by kinetra::write_fault(): the ring and an
    /// error record with `what` at the log's time as `<stem>.fault.jsonl`, and what `store`
    /// writes, the state's snapshot, as `<stem>.snapshot.txt`. `<stem>` is the run's file without
    /// `.jsonl`, or, without a folder, log_file_name()'s stem in the data folder's `logs`
    /// folder. Reports the files, or why they could not be written, on the errors stream as an
    /// error record and returns the snapshot's path or std::nullopt; never throws. The files are
    /// the last fault's: a second fault in the same run writes over the first's, which
    /// guarded_tick() never makes, as it lets the throw end the run.
    std::optional<std::filesystem::path>
    write_fault(std::string_view what, const std::function<void(std::ostream &)> &store) noexcept;

  private:
    // Declared before the log, so the log and its sinks go first.
    std::unique_ptr<std::ofstream> stream_;
    std::optional<std::filesystem::path> file_;
    std::string lab_;
    std::uint32_t seed_{};
    std::chrono::system_clock::time_point start_{};
    kinetra::Log log_;
    kinetra::RingLogSink *ring_{};
};

/// Runs `tick()` and returns what it returns. When it throws a std::exception and `log` is not
/// null, writes the fault first (RunLog::write_fault()), with `store(out)` writing the state's
/// snapshot; the exception then propagates as it was.
template <class Store, class Tick> decltype(auto) guarded_tick(RunLog *log, Store &&store, Tick &&tick) {
    try {
        return std::forward<Tick>(tick)();
    } catch (const std::exception &error) {
        if (log)
            log->write_fault(error.what(), store);
        throw;
    }
}

} // namespace kinetra_lab
