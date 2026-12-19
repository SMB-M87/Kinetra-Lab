#pragma once
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace bench {
struct RunRecord {
    std::string experiment_file, experiment_fingerprint, experiment_text;
    std::string lab_commit, kinetra_commit, build_type, compiler;
    unsigned jobs{}, hardware_threads{};
    std::string started;
    double wall_seconds{};
    std::optional<double> budget_seconds;
    std::size_t runs{};
};

std::string run_json(const RunRecord &record);

RunRecord parse_run_json(std::string_view text);

std::string utc_now();
}
