#pragma once
#include "bench/comparison.h"
#include "bench/experiment_file.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bench {
struct Parameter {
    std::string name;
    std::string path;
    double low{}, high{};
    bool logarithmic{};
    bool integer{};
    std::optional<double> start;

    double value(double unit) const;
    double unit(double value) const;
};

struct TuningFile {
    std::string description;
    std::string experiment;
    std::optional<std::string> baseline;
    std::optional<std::vector<std::string>> scenarios;
    std::optional<std::vector<std::uint32_t>> seeds;
    std::vector<std::uint32_t> validation_seeds;
    std::vector<Parameter> parameters;
    std::string metric;
    std::vector<Gate> constraints;
    std::uint32_t seed{};
    std::size_t generations{}, evaluations{};
    std::size_t population{};
    double initial_step{0.3};
};

TuningFile parse_tuning_file(std::string_view text);

TuningFile load_tuning_file(const std::filesystem::path &path);

ExperimentFile training_experiment(const TuningFile &tuning, const ExperimentFile &experiment);

std::string variant_with(const ExperimentFile &training, std::span<const Parameter> parameters,
                         std::span<const double> values);

std::string readable_variant(std::string_view variant_settings);

std::optional<double> value_at(std::string_view variant_settings, std::string_view path);

std::string validation_experiment(const TuningFile &tuning, const ExperimentFile &training,
                                  std::string_view experiment_text, std::string_view tuned_settings);

struct WorstSeed {
    std::string scenario;
    std::uint32_t seed{};
    double value{}, share{};
    bool scored{true};
    bool has_data{true};
};

struct Score {
    double score{};
    std::vector<WorstSeed> scenarios;
    std::size_t worst{};
};

std::vector<std::string> unjudged_gates(const ExperimentFile &experiment, const ExperimentFile &training);

Score score_runs(std::span<const RunValues> baseline, std::span<const RunValues> candidate,
                 std::size_t metric, Direction direction);

std::vector<std::string> failed_constraints(const Objective &constraints, std::span<const RunValues> baseline,
                                            std::span<const RunValues> candidate);

std::vector<std::string> unmeasured_scenarios(const Metric &metric, const Score &score);

double ranking_value(double score, Direction direction, std::size_t failed);

struct TuningRow {
    std::size_t generation{};
    std::size_t candidate{};
    std::vector<std::optional<double>> values;
    Score score;
    std::vector<std::string> failed;
    double ranking{};
};

std::string constraint_name(const Gate &gate);

class TimeBudget {
  public:
    explicit TimeBudget(std::optional<double> seconds) : seconds_(seconds) {}

    void ran(std::size_t runs, double seconds);
    double needed(std::size_t runs) const { return double(runs) * seconds_per_run_; }
    bool fits(std::size_t runs, double elapsed) const;

  private:
    std::optional<double> seconds_;
    double seconds_per_run_{};
};

std::size_t best_row(std::span<const TuningRow> rows);

std::string tuning_csv(std::span<const Parameter> parameters, std::span<const TuningRow> rows);

struct TuningReport {
    std::string title, tuning_file, experiment_file, baseline;
    Metric metric;
    std::span<const Parameter> parameters;
    std::span<const std::string> constraints;
    std::string stop;
    std::size_t generations{}, evaluations{};
    const TuningRow *baseline_row{}, *best{};
    std::string tuned_settings;
    std::span<const std::uint32_t> validation_seeds;
    Score validation_baseline, validation_tuned;
    std::optional<int> gate_status;
    std::string validation_report;
    std::vector<std::string> unjudged_gates{};
};

bool worst_seeds_better(const Score &baseline, const Score &tuned, Direction direction);

int tuning_status(const TuningReport &report);

std::string tuning_markdown(const TuningReport &report);
}
