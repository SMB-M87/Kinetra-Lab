#pragma once
#include "bench/comparison.h"

#include <kinetra/experiment/runner.h>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bench {
struct Gate {
    std::string metric;
    double margin{};
    Rule rule{Rule::equivalent};
    double floor{};
    double limit{};
    std::optional<std::vector<std::string>> scenarios{};
};

struct ExperimentFile {
    std::string lab;
    std::string description;
    double seconds{};
    std::optional<double> budget_seconds;
    double warmup_seconds{};
    kinetra::Experiment matrix;
    std::vector<std::string> variant_settings;
    std::optional<std::size_t> baseline;
    std::vector<Gate> gates;
};

ExperimentFile parse_experiment_file(std::string_view text);

ExperimentFile load_experiment_file(const std::filesystem::path &path);

std::string read_file(const std::filesystem::path &path);
}
