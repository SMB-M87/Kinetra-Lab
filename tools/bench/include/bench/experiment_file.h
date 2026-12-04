#pragma once
// The experiment file of kinetra_bench: what every lab's experiment has (its lab, its simulated
// seconds, its scenarios, seeds and variants), read and checked here; what a scenario name and a
// variant's settings mean is the lab adapter's.
#include "bench/comparison.h"

#include <kinetra/experiment/runner.h>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bench {
/// One of an experiment's gates: a metric of the lab that decides, asking for equivalence
/// within `margin`, under Rule::not_worse only that the candidate is no worse than the
/// larger of `floor` and `margin` as a share of the baseline, or under Rule::at_most that every
/// run of the candidate stays at or below `limit`; the lab's tiers that are no gate
/// are reported, and a decided difference there is a finding. For long metamorphic runs
/// (settled with the user on 2026-12-03) and convergence checks (#244, D1), which gate several
/// metrics at once.
struct Gate {
    /// A metric of the lab by its name in comparison.csv (`products_per_hour`): usually one of its
    /// tiers, or a metric that is none.
    std::string metric;
    /// The margin, a fraction of the baseline as a tier's: zero or more. Under Rule::not_worse,
    /// the file's `relative`.
    double margin{};
    /// The file's `rule`: `equivalent` (the default), `not_worse`, `at_most` or `better`.
    Rule rule{Rule::equivalent};
    /// Under Rule::not_worse, the file's `floor`, in the metric's units per run; zero otherwise.
    double floor{};
    /// Under Rule::at_most, the file's `limit`: the largest value a run of the candidate may
    /// have, in the metric's units per run, zero or more; zero otherwise.
    double limit{};
};

/// An experiment file, read and checked: every variant × scenario × seed of `matrix` is a run.
struct ExperimentFile {
    /// The lab whose adapter runs it (`i4sim`), nonempty.
    std::string lab;
    std::string description;
    /// Simulated seconds per run, positive; the lab turns them into ticks at each variant's step.
    double seconds{};
    /// The wall time the whole experiment should take, in seconds; reported against, never
    /// enforced.
    std::optional<double> budget_seconds;
    /// Simulated seconds at the start of each run that its throughput and waiting leave out, so
    /// that they measure a filled factory (D5); at least 0 and less than `seconds`. A lab
    /// without such metrics refuses a warm-up.
    double warmup_seconds{};
    /// The variants in the file's order, the scenarios and the seeds as written; the seeds of a
    /// range in ascending order.
    kinetra::Experiment matrix;
    /// The JSON text of each variant's object, parallel to `matrix.variants`, for the lab to read.
    std::vector<std::string> variant_settings;
    /// The variant every other variant is compared with, an index into `matrix.variants`; none
    /// when the file names no `baseline`, and `run` then compares nothing.
    std::optional<std::size_t> baseline;
    /// The gates of the comparison, in the file's order, each on another metric; empty: every
    /// tier of the lab decides in its order. The lab checks that each names one of its metrics.
    std::vector<Gate> gates;
};

/// Reads an experiment file's JSON text: `lab`, `seconds`, `scenarios`, `seeds` and `variants`,
/// and optionally `description`, `budgetSeconds`, `warmupSeconds`, `baseline`, the name of a variant, and
/// `gates`, a list of objects `{"metric": NAME, "margin": FRACTION}`, or `{"metric": NAME, "rule":
/// "not_worse", "floor": AMOUNT, "relative": FRACTION}` for a one-sided gate, or `{"metric": NAME, "rule":
/// "at_most", "limit": AMOUNT}` for an absolute one, or `{"metric": NAME, "rule": "better", "margin":
/// FRACTION}` for one that asks a gain beyond the margin. `seeds` is a list of whole numbers or a range
/// `{"from": F, "count": N}`; `variants` an object of named JSON objects, kept in the file's order. Throws
/// std::runtime_error naming the problem: not JSON, an unknown property, a wrong type, no scenarios, seeds or
/// variants, a duplicate scenario or seed, a variant name that is not letters, digits,
/// `-` and `_`, two variant names that differ only in case, a seed or range outside 0 to 4294967295, seconds
/// that are not positive, a warm-up outside 0 to less than seconds, a baseline that names no variant, gates
/// that are no nonempty list, or a gate without a metric's name, with a metric that another gate names, with
/// a margin that is not a finite number of zero or more, with an unknown rule, or under `not_worse` with a
/// margin, without a floor or relative of zero or more, or with both zero; under `at_most` with a margin,
/// floor or relative, or without a limit of zero or more; under `equivalent` a floor or relative is refused,
/// and under every rule but `at_most` a limit. The single `gate` of earlier files is refused with a pointer
/// to `gates`.
ExperimentFile parse_experiment_file(std::string_view text);

/// parse_experiment_file() of the file at `path`; errors name the file.
ExperimentFile load_experiment_file(const std::filesystem::path &path);

/// The whole file at `path`, byte for byte. Throws std::runtime_error when it cannot be read.
std::string read_file(const std::filesystem::path &path);
} // namespace bench
