#pragma once
// The lab-neutral part of `kinetra_bench tune` (#248, step 7): the tuning file, the scaling of
// each parameter to CMA-ES's unit cube, the candidates' variant objects, the score of a
// candidate (its worst training seed, as a share of the baseline's mean), the rank of a
// candidate that fails a constraint, tuning.csv and the tuning's report.md. The search itself is
// Kinetra's kinetra::CmaEs; main.cpp runs the candidates through a lab's adapter.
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
/// One tuned parameter: a number at a place in the variant object, searched within a range.
struct Parameter {
    /// The name in tuning.csv and the report: letters, digits, `-` and `_`.
    std::string name;
    /// Where the number goes in the variant object, a JSON pointer (`/forces/pursue`); the
    /// objects on the way are made when the baseline's object lacks them.
    std::string path;
    /// The range, finite and `low` below `high`; both positive for a logarithmic scale, and for
    /// an integer parameter with a whole number between them.
    double low{}, high{};
    /// Searched on a logarithmic scale, so that each factor weighs the same: for a quantity that
    /// spans orders of magnitude, such as a budget.
    bool logarithmic{};
    /// Rounded to the nearest whole number within the range.
    bool integer{};
    /// The first mean of the search; none for the baseline's value at `path` when it has a
    /// number there, otherwise the middle of the range (on its scale).
    std::optional<double> start;

    /// The parameter's value at `unit` in [0, 1], the cube's coordinate: linear or logarithmic
    /// between `low` and `high`, rounded when integer, and always within the range. The
    /// logarithm and exponential are Kinetra's portable ones, so a seed gives the same values on
    /// every platform.
    double value(double unit) const;
    /// The cube's coordinate of `value`, clamped to [0, 1]: the inverse of value() before its
    /// rounding.
    double unit(double value) const;
};

/// A tuning file, read and checked: what to tune, against what, by which measure, under which
/// constraints, and how long.
struct TuningFile {
    std::string description;
    /// The experiment file the candidates run, as written, relative to the tuning file: its lab,
    /// seconds, variants (the baseline among them) and gates.
    std::string experiment;
    /// The variant every candidate starts from and is measured against; none for the
    /// experiment's `baseline`.
    std::optional<std::string> baseline;
    /// The scenarios to tune on, a subset of the experiment's; none for all of them.
    std::optional<std::vector<std::string>> scenarios;
    /// The training seeds; none for the experiment's.
    std::optional<std::vector<std::uint32_t>> seeds;
    /// The held-out seeds of the validation, none of them a training seed: by default 101 to
    /// 130 (D10 of #248).
    std::vector<std::uint32_t> validation_seeds;
    std::vector<Parameter> parameters;
    /// The tuned metric, by its name in comparison.csv (`pursuit_s`).
    std::string metric;
    /// Constraints, written as an experiment's gates: a candidate that does not pass one ranks
    /// after every candidate that passes them all, by the number it fails.
    std::vector<Gate> constraints;
    /// CMA-ES's seed.
    std::uint32_t seed{};
    /// The budget: generations and evaluations at most, 0 for no limit; at least one is set.
    std::size_t generations{}, evaluations{};
    /// Candidates per generation; 0 for CMA-ES's default 4 + floor(3 ln n).
    std::size_t population{};
    /// The first step size in units of the cube's side, positive and at most 1.
    double initial_step{0.3};
};

/// Reads a tuning file's JSON text: `experiment`, `parameters` (a list of `{"name", "path",
/// "min", "max"}` with optionally `"scale": "linear"` or `"log"`, `"integer": true` and
/// `"start"`), `metric`, `seed`, and `generations` or `evaluations`; optionally `description`,
/// `baseline`, `scenarios`, `seeds`, `validationSeeds`, `constraints` (gates, as an
/// experiment's), `population` and `initialStep`. Throws std::runtime_error naming the problem:
/// not JSON, an unknown property, a wrong type, a missing field, no parameters, a duplicate
/// parameter name or path, a path that is no JSON pointer, a range that is empty or not finite,
/// a logarithmic range that is not positive, an integer range without a whole number, a start
/// outside the range, a duplicate scenario, a validation seed that is also a training seed,
/// neither generations nor evaluations, evaluations below the population, a population of 1,
/// or an initial step outside (0, 1].
TuningFile parse_tuning_file(std::string_view text);

/// parse_tuning_file() of the file at `path`; errors name the file.
TuningFile load_tuning_file(const std::filesystem::path &path);

/// What the candidates of a tuning run: the experiment restricted to the tuning's scenarios and
/// training seeds, with the baseline its only variant, with the experiment's gates. Throws
/// std::runtime_error when the baseline names no variant of the experiment (or the experiment
/// names none and the tuning neither), when it is called `tuned`, when a scenario is not the
/// experiment's, or when a validation seed is a training seed.
ExperimentFile training_experiment(const TuningFile &tuning, const ExperimentFile &experiment);

/// The JSON object text of the baseline variant of `training` (training_experiment()'s) with
/// each parameter set to its value, in the order of `parameters`. Throws std::runtime_error when
/// a path runs through a value that is no object.
std::string variant_with(const ExperimentFile &training, std::span<const Parameter> parameters,
                         std::span<const double> values);

/// A variant's JSON object text indented for a reader, as tuned.json holds it, ending in a
/// newline.
std::string readable_variant(std::string_view variant_settings);

/// The number at `path` in a variant's JSON object text, or none.
std::optional<double> value_at(std::string_view variant_settings, std::string_view path);

/// The validation's experiment file text: `experiment_text` (the experiment file's text) on the
/// tuning's scenarios and held-out seeds, with two variants, the baseline and `tuned`
/// (`tuned_settings`, its object's text), the baseline as `baseline`, the experiment's gates,
/// and no `budgetSeconds`, which was the whole experiment's.
std::string validation_experiment(const TuningFile &tuning, const ExperimentFile &training,
                                  std::string_view experiment_text, std::string_view tuned_settings);

/// The worst seed of one scenario: its seed and the metric's value there, and that value as a
/// share of the baseline's mean on the scenario.
struct WorstSeed {
    std::string scenario;
    std::uint32_t seed{};
    double value{}, share{};
    /// False when the baseline's mean on the scenario is zero: no share can be taken of it
    /// (`share` stays zero), so the scenario stays out of the score; its runs still judge the
    /// constraints, and in the validation its worst seed may not get worse (worst_seeds_better()).
    bool scored{true};
};

/// A candidate's score by the best worst seed (D10 of #248): per scenario its worst training
/// seed in the tuned metric as a share of the baseline's mean there, and the worst of these
/// shares over the scored scenarios, those whose baseline mean is not zero. Lower is better for
/// a metric whose direction is Direction::lower_is_better, higher otherwise.
struct Score {
    double score{};
    /// The worst seed of every scenario, in the order of the runs, and the index of the worst
    /// scored scenario among them.
    std::vector<WorstSeed> scenarios;
    std::size_t worst{};
};

/// The score of `candidate`'s runs in metric `metric` (an index into each run's values) against
/// `baseline`'s runs of the same scenarios. A scenario whose baseline mean is zero is not scored
/// (WorstSeed::scored). Throws std::runtime_error when the candidate has no run, a scenario has
/// no baseline run, or the baseline's mean is zero on every scenario, so that nothing is scored.
Score score_runs(std::span<const RunValues> baseline, std::span<const RunValues> candidate,
                 std::size_t metric, Direction direction);

/// What CMA-ES is told for a candidate with `score` that fails `failed` constraints, lower being
/// better: the score oriented so that lower is better, within ±1e6, plus 1e7 per failed
/// constraint, so that a candidate that fails a constraint ranks after every candidate that
/// passes them all, and one that fails more after one that fails fewer.
double ranking_value(double score, Direction direction, std::size_t failed);

/// One evaluated candidate, a line of tuning.csv.
struct TuningRow {
    /// 0 for the baseline, then from 1.
    std::size_t generation{};
    /// The candidate's index in its generation, from 1; 0 for the baseline.
    std::size_t candidate{};
    /// One value per parameter; none for a parameter the baseline's object does not set.
    std::vector<std::optional<double>> values;
    Score score;
    /// The constraints that failed, by their metric's name, and `invariants` for a run that
    /// violated one.
    std::vector<std::string> failed;
    /// ranking_value(): what CMA-ES was told; the baseline's is not told.
    double ranking{};
};

/// The index of the best candidate among `rows` (row 0 the baseline, which is no candidate): the
/// lowest ranking, the earliest on ties, so one that fails a constraint is chosen only when every
/// candidate fails one. Throws std::invalid_argument without a candidate.
std::size_t best_row(std::span<const TuningRow> rows);

/// The text of tuning.csv: a header (`generation,candidate`, the parameters' names, `score`,
/// `worst_scenario`, `worst_seed`, `worst_value`, `failed_constraints`, `ranking`) and a line
/// per row; numbers in their shortest form that reads back exactly, so the same tuning gives
/// the same file.
std::string tuning_csv(std::span<const Parameter> parameters, std::span<const TuningRow> rows);

/// What the tuning's report.md says.
struct TuningReport {
    std::string title, tuning_file, experiment_file, baseline;
    /// The tuned metric: its name, its label and its direction.
    Metric metric;
    std::span<const Parameter> parameters;
    std::span<const std::string> constraints;
    /// Why CMA-ES stopped, the generations and the evaluations.
    std::string stop;
    std::size_t generations{}, evaluations{};
    /// The baseline's row and the best candidate's.
    const TuningRow *baseline_row{}, *best{};
    /// The tuned variant's object text.
    std::string tuned_settings;
    /// The validation: the held-out seeds, the worst seed per scenario of the baseline and of
    /// the tuned variant, the comparison's status (verdict_status(), 0 without one) and where its
    /// report is.
    std::span<const std::uint32_t> validation_seeds;
    Score validation_baseline, validation_tuned;
    std::optional<int> gate_status;
    std::string validation_report;
};

/// Whether the tuned variant's worst held-out seed beats the baseline's in every scored scenario
/// and is not worse in every other one.
bool worst_seeds_better(const Score &baseline, const Score &tuned, Direction direction);

/// The tuning's exit status: 0 when the best candidate passes every constraint, its worst
/// held-out seeds pass worst_seeds_better() and the validation's comparison passes;
/// otherwise 1, or 3 when only the comparison is inconclusive.
int tuning_status(const TuningReport &report);

/// The text of report.md: the tuning, the parameters with the baseline's and the tuned values,
/// the search and its stop, the score of the best candidate and its worst training seeds, and
/// the validation on held-out seeds with its conclusion.
std::string tuning_markdown(const TuningReport &report);
} // namespace bench
