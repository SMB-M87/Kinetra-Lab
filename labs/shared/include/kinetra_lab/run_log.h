#pragma once

#include <kinetra/simulation/log.h>
#include <kinetra/simulation/snapshot.h>
#include <kinetra/view/camera.h>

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

namespace kinetra_lab {

struct LogOptions {
    std::optional<std::filesystem::path> folder{};
    std::vector<std::pair<std::string, kinetra::LogLevel>> levels{};
};

inline constexpr std::string_view log_usage = "[--log DIR|data] [--log-level [CATEGORY=]LEVEL]";

inline constexpr std::string_view log_in_data_folder = "data";

inline constexpr int window_width = kinetra::default_window_width;
inline constexpr int window_height = kinetra::default_window_height;

bool log_argument(std::string_view option, std::string_view value, LogOptions &options);

std::string log_file_name(std::string_view lab, std::uint32_t seed,
                          std::chrono::system_clock::time_point time);

inline constexpr std::size_t fault_records = 1000;

class RunLog {
  public:
    RunLog(const LogOptions &options, std::string_view lab, std::uint32_t seed, std::ostream &errors);
    RunLog(const RunLog &) = delete;
    RunLog &operator=(const RunLog &) = delete;
    RunLog(RunLog &&) = delete;
    RunLog &operator=(RunLog &&) = delete;
    ~RunLog() = default;

    kinetra::Log &log() { return log_; }
    const std::optional<std::filesystem::path> &file() const { return file_; }
    const kinetra::RingLogSink &ring() const { return *ring_; }

    std::optional<std::filesystem::path>
    write_fault(std::string_view what, const std::function<void(std::ostream &)> &store) noexcept;

  private:
    std::unique_ptr<std::ofstream> stream_;
    std::optional<std::filesystem::path> file_;
    std::string lab_;
    std::uint32_t seed_{};
    std::chrono::system_clock::time_point start_{};
    kinetra::Log log_;
    kinetra::RingLogSink *ring_{};
};

template <class Store, class Tick> decltype(auto) guarded_tick(RunLog *log, Store &&store, Tick &&tick) {
    try {
        return std::forward<Tick>(tick)();
    } catch (const std::exception &error) {
        if (log)
            log->write_fault(error.what(), store);
        throw;
    }
}

}
