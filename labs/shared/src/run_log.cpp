#include "kinetra_lab/run_log.h"

#include "kinetra_lab/storage.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace kinetra_lab {

bool log_argument(std::string_view option, std::string_view value, LogOptions &options) {
    if (option == "--log") {
        if (value.empty())
            throw std::invalid_argument("--log needs a folder, or data");
        options.folder = value == log_in_data_folder ? data_folder() / "logs" : utf8_path(value);
        return true;
    }
    if (option != "--log-level")
        return false;
    const auto equals = value.find('=');
    const auto category = equals == std::string_view::npos ? std::string_view{} : value.substr(0, equals);
    const auto name = equals == std::string_view::npos ? value : value.substr(equals + 1);
    const auto level = kinetra::parse_log_level(name);
    if (!level)
        throw std::invalid_argument("--log-level takes off, error, warn, info, debug or trace, not '" +
                                    std::string(name) + "'");
    // The log checks the category's form; a probe refuses a malformed one here, before the run.
    if (equals != std::string_view::npos)
        kinetra::Log().set_level(category, *level);
    options.levels.emplace_back(std::string(category), *level);
    return true;
}

std::string log_file_name(std::string_view lab, std::uint32_t seed, std::chrono::system_clock::time_point time) {
    const auto seconds = std::chrono::floor<std::chrono::seconds>(time);
    const auto days = std::chrono::floor<std::chrono::days>(seconds);
    const std::chrono::year_month_day date(days);
    const std::chrono::hh_mm_ss clock(seconds - days);
    std::ostringstream name;
    name << lab << '-' << seed << '-' << std::setfill('0') << std::setw(4) << int(date.year()) << std::setw(2)
         << unsigned(date.month()) << std::setw(2) << unsigned(date.day()) << 'T' << std::setw(2)
         << clock.hours().count() << std::setw(2) << clock.minutes().count() << std::setw(2)
         << clock.seconds().count() << "Z.jsonl";
    return name.str();
}

RunLog::RunLog(const LogOptions &options, std::string_view lab, std::uint32_t seed, std::ostream &errors) {
    if (lab.empty())
        throw std::invalid_argument("A run log needs the lab's name");
    for (const auto &[category, level] : options.levels) {
        if (category.empty())
            log_.set_level(level);
        else
            log_.set_level(category, level);
    }
    log_.add_sink<kinetra::TextLogSink>(errors, kinetra::LogLevel::warn);
    if (options.folder) {
        std::error_code error;
        std::filesystem::create_directories(*options.folder, error);
        if (error)
            throw std::runtime_error("Cannot make the log folder " + utf8_text(options.folder->u8string()) +
                                     ": " + error.message());
        const auto name = log_file_name(lab, seed, std::chrono::system_clock::now());
        auto path = *options.folder / utf8_path(name);
        const auto stem = name.substr(0, name.size() - std::string_view(".jsonl").size());
        for (int number = 2; std::filesystem::exists(path); ++number)
            path = *options.folder / utf8_path(stem + '-' + std::to_string(number) + ".jsonl");
        stream_ = std::make_unique<std::ofstream>(path, std::ios::binary);
        if (!*stream_)
            throw std::runtime_error("Cannot write the log file " + utf8_text(path.u8string()));
        file_ = path;
        log_.add_sink<kinetra::JsonLinesLogSink>(*stream_, kinetra::LogLevel::trace);
    }
    const auto category = std::string(lab) + ".run";
    log_.info(category, "started",
              {{"seed", seed}, {"file", file_ ? utf8_text(file_->generic_u8string()) : std::string()}});
}

} // namespace kinetra_lab
