#pragma once
#include <kinetra/experiment/statistics.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bench {
enum class Direction { lower_is_better, higher_is_better };

enum class Pooling {
    log_ratio,
    difference,
    log_ratio_where_defined,
};

struct Metric {
    std::string name;
    std::string label;
    Direction direction{Direction::lower_is_better};
    Pooling pooling{Pooling::difference};
    bool zero_goal{};
    double continuity{};
    bool zero_is_none{};

    bool zero_means_none() const { return zero_goal || zero_is_none; }
};

enum class Rule {
    equivalent,
    not_worse,
    at_most,
    better,
};

struct Tier {
    std::size_t metric{};
    double margin{};
    Rule rule{Rule::equivalent};
    double floor{};
    double limit{};
};

struct ScenarioGate {
    std::size_t metric{};
    double margin{};
    Rule rule{Rule::equivalent};
    double floor{};
    std::vector<std::string> scenarios;
    std::size_t pooled_before{};

    bool covers(std::string_view scenario) const;
};

struct Objective {
    std::vector<Metric> metrics;
    std::vector<Tier> tiers;
    std::vector<std::size_t> gates;
    std::vector<ScenarioGate> scenario_gates{};
    std::vector<std::string> scenarios{};

    bool gated(std::size_t t) const;
    bool has_gates() const { return !gates.empty() || !scenario_gates.empty(); }
};

struct RunValues {
    std::string variant, scenario;
    std::uint32_t seed{};
    std::vector<double> values;
    std::string replay;
    std::vector<std::size_t> without_data{};

    bool has_data(std::size_t metric) const;
};

struct Pair {
    std::uint32_t seed{};
    std::vector<double> baseline, candidate;
    std::string candidate_replay;
    std::vector<std::size_t> baseline_without_data{}, candidate_without_data{};
};

struct Pairing {
    std::string candidate, baseline;
    std::vector<std::string> scenarios;
    std::vector<std::vector<Pair>> pairs;
};

std::vector<Pairing> pair_variants(std::span<const RunValues> runs, std::string_view baseline);

std::vector<Pairing> pair_outputs(std::span<const RunValues> baseline, std::span<const RunValues> candidate,
                                  std::string_view baseline_name);

Objective with_gate(Objective objective, std::string_view metric, double margin, Rule rule = Rule::equivalent,
                    double floor = 0, double limit = 0);

Objective with_scenario_gate(Objective objective, std::string_view metric, double margin,
                             Rule rule = Rule::equivalent, double floor = 0,
                             std::vector<std::string> scenarios = {});

enum class Verdict { better, equivalent, worse, inconclusive, not_worse, within_limit, not_better };

std::string_view verdict_name(Verdict verdict);

Verdict judge(const std::optional<kinetra::Interval> &worse_oriented, double margin);

Verdict judge_not_worse(const std::optional<kinetra::Interval> &worse_oriented, double bound);

Verdict judge_at_most(double largest, double limit);

enum class Evidence { both_sides, neither_side, one_side };

struct ComparisonRow {
    std::size_t metric{};
    std::string scenario;
    std::size_t pairs{};
    double baseline_mean{}, candidate_mean{};
    Pooling statistic{Pooling::difference};
    std::vector<std::string> left_out;
    Evidence evidence{Evidence::both_sides};
    std::vector<std::string> one_sided;
    std::size_t corrected{};
    double estimate{};
    std::optional<kinetra::Interval> interval;
    double confidence{0.95};
    std::optional<double> relative_change;
    std::optional<kinetra::Interval> relative_interval;
    std::optional<double> effect_size;
    std::size_t wins{}, ties{}, losses{};
    std::optional<double> correlation;
    std::optional<double> p_value;
    std::optional<std::uint32_t> worst_seed;
    double worst_value{};
    std::string worst_replay;
    std::size_t candidate_nonzero{};
    std::optional<std::size_t> tier;
    double margin{};
    std::optional<Verdict> verdict;
};

struct CandidateResult {
    std::string candidate, baseline;
    std::vector<ComparisonRow> rows;
    Verdict verdict{Verdict::equivalent};
    std::optional<std::size_t> deciding_tier;
    bool gated{};
    std::vector<std::size_t> failed_gates;
    std::vector<std::size_t> findings;
    std::vector<std::optional<Verdict>> scenario_gate_verdicts;
    std::optional<std::size_t> deciding_scenario_gate;
    std::vector<std::size_t> failed_scenario_gates;

    bool scenario_gate_failed(std::size_t g) const;
};

struct ComparisonSettings {
    double alpha{0.05};
    kinetra::BootstrapSettings bootstrap{};
};

std::vector<CandidateResult> compare(const Objective &objective, std::span<const Pairing> pairings,
                                     const ComparisonSettings &settings = {});

std::vector<const ComparisonRow *> failing_scenarios(const ScenarioGate &gate, const CandidateResult &result);

std::vector<std::string> unjudged_scenarios(std::span<const std::string> gate,
                                            std::span<const std::string> experiment,
                                            std::span<const std::string> ran);

std::vector<std::string> unjudged_scenarios(const Objective &objective, const ScenarioGate &gate,
                                            const CandidateResult &result);

std::string unjudged_text(std::span<const std::string> scenarios);

int verdict_status(std::span<const CandidateResult> results);

std::string comparison_csv(const Objective &objective, std::span<const CandidateResult> results);

struct ReportContext {
    std::string title;
    std::vector<std::string> facts;
};

std::string report_markdown(const Objective &objective, std::span<const CandidateResult> results,
                            const ReportContext &context, const ComparisonSettings &settings = {});
}
