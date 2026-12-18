#include "kinetra_lab/run_log.h"

#include "kinetra_lab/storage.h"

#include <exception>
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

std::string log_file_name(std::string_view lab, std::uint32_t seed,
                          std::chrono::system_clock::time_point time) {
    return std::string(lab) + '-' + std::to_string(seed) + '-' + time_stamp(time) + ".jsonl";
}

RunLog::RunLog(const LogOptions &options, std::string_view lab, std::uint32_t seed, std::ostream &errors)
    : lab_(lab), seed_(seed), start_(std::chrono::system_clock::now()) {
    if (lab.empty())
        throw std::invalid_argument("A run log needs the lab's name");
    ring_ = &log_.add_sink<kinetra::RingLogSink>(fault_records);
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
        const auto name = log_file_name(lab, seed, start_);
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

std::optional<std::filesystem::path>
RunLog::write_fault(std::string_view what, const std::function<void(std::ostream &)> &store) noexcept {
    std::string category, why;
    try {
        category = lab_ + ".run";
        std::filesystem::path stem;
        if (file_) {
            stem = *file_;
            stem.replace_extension();
        } else {
            const auto folder = data_folder() / "logs";
            std::filesystem::create_directories(folder);
            const auto name = log_file_name(lab_, seed_, start_);
            stem = folder / utf8_path(name.substr(0, name.size() - std::string_view(".jsonl").size()));
        }
        auto records_path = stem, snapshot_path = stem;
        records_path += ".fault.jsonl";
        snapshot_path += ".snapshot.txt";
        std::ofstream records(records_path, std::ios::binary), snapshot(snapshot_path, std::ios::binary);
        if (!records || !snapshot)
            throw std::runtime_error("cannot open " + utf8_text(records_path.u8string()));
        struct Stored {
            const std::function<void(std::ostream &)> &write;
            void store(std::ostream &out) const { write(out); }
        };
        kinetra::write_fault(what, log_.time(), *ring_, Stored{store}, records, snapshot);
        if (!records || !snapshot)
            throw std::runtime_error("cannot write " + utf8_text(snapshot_path.u8string()));
        log_.error(category, "fault",
                   {{"what", std::string(what)},
                    {"records", utf8_text(records_path.generic_u8string())},
                    {"snapshot", utf8_text(snapshot_path.generic_u8string())}});
        return snapshot_path;
    } catch (const std::exception &error) {
        why = error.what();
    } catch (...) {
        why = "an exception of an unknown type";
    }
    // Reporting must not throw out of a noexcept function either.
    try {
        log_.error(category, "fault not written", {{"what", std::string(what)}, {"why", why}});
    } catch (...) {
        return std::nullopt;
    }
    return std::nullopt;
}

} // namespace kinetra_lab
