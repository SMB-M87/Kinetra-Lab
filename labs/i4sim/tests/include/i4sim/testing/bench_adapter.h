#pragma once
// i4sim's adapter for kinetra_bench (tools/bench): an experiment's scenarios are floors, its
// variants motion configurations, and a run is run_motion() of one floor, seed and variant for
// the experiment's simulated seconds. kinetra_bench reads the experiment file, runs the matrix on
// Kinetra's runner and writes the tables; this adapter gives what only i4sim knows: the floors,
// the variants' settings, one run, its columns, its event log and the summary per variant.
//
// runs.csv keeps the columns of the sweep this adapter replaced, `mode` and `blueprint` for the
// variant and the scenario among them, so that its recording compares equal.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/motion_run.h"

#include <kinetra/experiment/runner.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim::test {
/// A variant of an experiment: a named motion configuration.
struct BenchVariant {
    /// Letters, digits, `-` and `_`.
    std::string name;
    MotionSettings settings;
};

/// A scenario of an experiment: a floor, its name as the experiment file writes it, and the
/// blueprint it names.
struct BenchFloor {
    std::string name;
    std::filesystem::path path;
    Blueprint blueprint;
};

/// i4sim's side of one experiment, built from its file's matrix. Every member function is safe
/// to call from several threads at once: a run shares nothing with another.
class BenchAdapter {
  public:
    /// What one run gives; kinetra_bench reads its `ticks` and its wall time `seconds`.
    using Result = MotionRun;

    /// The compared columns of runs.csv, the key first.
    static constexpr std::string_view columns =
        "mode,blueprint,seed,completed,contacts,contact_ticks,acceleration_change,waiting_ticks,stuck_movers,"
        "stuck_at_end,passing_plans,passing_cancelled,passing_contacts,contact_episodes,safety_stops,"
        "safety_stop_ticks,ticks";

    /// Loads the floor of every scenario of `experiment` and reads the motion settings of every
    /// variant from `variant_settings`, the JSON object of each, parallel to
    /// `experiment.variants`, as a scenario writes `motion` (see parse_motion_settings()). A
    /// floor is a catalog name (`3840x2400`), the test fixture `test-environment`, or a path
    /// ending in `.json`, relative to `base`. Each run simulates `seconds` at its variant's step
    /// (see ticks()). Throws std::runtime_error naming the problem: invalid settings, two floors
    /// whose files share a name in any case (their event logs would be one file), a blueprint
    /// that does not load, or seconds that would give some variant more than 100,000,000 ticks.
    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds, const std::filesystem::path &base);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    const std::vector<BenchFloor> &floors() const { return floors_; }
    double seconds() const { return seconds_; }

    /// Ticks a run of `variant` takes to simulate seconds() at its step, rounded up: at the
    /// default 200 steps per second, 250 seconds are 50,000 ticks.
    std::uint64_t ticks(const BenchVariant &variant) const;

    /// Runs `run` (indices into variants() and floors(), and its seed) with run_motion(), and
    /// writes its event log to `event_log` when given, which the result then does not keep.
    /// Throws what run_motion() and write_events() throw.
    MotionRun run(const kinetra::ExperimentRun &run,
                  const std::optional<std::filesystem::path> &event_log) const;

    /// Writes the result columns of `result`, those of `columns` after the key, comma-separated.
    void write_values(std::ostream &out, const MotionRun &result) const;

    /// The event log file of `run` under an events directory: `variant/floor-seed.csv`, the
    /// floor by its file's name without `.json`.
    std::filesystem::path event_file(const kinetra::ExperimentRun &run) const;

    /// Writes the summary per variant as a table to `out`, and with `output` the files
    /// `summary.csv` (per variant) and `floors.csv` (per variant and floor) in that directory.
    void report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                std::span<const kinetra::ExperimentRun> runs, std::span<const MotionRun> results) const;

  private:
    std::vector<BenchVariant> variants_;
    std::vector<BenchFloor> floors_;
    double seconds_{};
};

/// i4sim's metrics and objective for kinetra_bench's paired comparison, read from runs.csv, so
/// that two outputs compare without running anything. Built from the variants' settings alone,
/// without loading a floor. Thread-safe once built.
///
/// The objective is the design's (#243), with the columns that exist until i4sim's new metrics:
/// tier 1 counts the contacts steering made or would have made, tier 2 throughput, tier 3
/// waiting by speed (`waiting_for_progress()`), which the measure by displacement joins later.
class BenchMetrics {
  public:
    /// A metric of runs.csv: its name with its unit, its label for a reader, whether a lower
    /// value is better, whether it is pooled over floors by log ratio (a positive rate) rather
    /// than by difference, and whether it should be zero in every run.
    struct Metric {
        std::string_view name, label;
        bool lower_is_better, log_ratio, zero_goal;
    };
    /// A tier of the objective: a metric by name and its margin, a fraction of the baseline.
    struct Tier {
        std::string_view metric;
        double margin;
    };

    static constexpr std::array metrics{
        // SAFETY STOP cuts every move that would touch, so contacts stay zero by construction:
        // each cut is a contact steering would have made. With SAFETY STOP off the cuts are zero
        // and the contacts count.
        Metric{"steering_contacts", "contacts and SAFETY STOP cuts", true, false, true},
        Metric{"products_per_hour", "products per simulated hour", false, true, false},
        // Mover-seconds by waiting_for_progress(), the speed of one step: the measure by
        // displacement comes with i4sim's new metrics.
        Metric{"waiting_mover_s", "mover-seconds waiting, by speed", true, false, false},
        Metric{"contacts", "contacts", true, false, true},
        Metric{"safety_stops", "SAFETY STOP cuts", true, false, true},
        Metric{"safety_stop_mover_s", "mover-seconds in SAFETY STOP", true, false, false},
        Metric{"contact_pair_s", "pair-seconds in contact", true, false, true},
        Metric{"contact_episodes", "contact episodes", true, false, true},
        Metric{"stuck_at_end", "movers stuck at the end", true, false, true},
        Metric{"acceleration_change", "summed change in acceleration, mm per step squared", true, false,
               false},
        Metric{"ticks_per_second", "ticks per wall-clock second", false, true, false},
    };
    /// Lexicographic, with the design's margins (D4): none on contacts, 1 % on throughput and
    /// 5 % on waiting.
    static constexpr std::array objective{
        Tier{"steering_contacts", 0},
        Tier{"products_per_hour", 0.01},
        Tier{"waiting_mover_s", 0.05},
    };

    /// Reads the steps per second of every variant from `variant_settings`, parallel to
    /// `variants`, as BenchAdapter does. Throws std::runtime_error as parse_motion_settings().
    BenchMetrics(std::span<const std::string> variants, std::span<const std::string> variant_settings);

    /// The value of every metric, in the order of `metrics`, of one line of runs.csv: `fields`
    /// holds its fields under BenchAdapter::columns and the timing columns `elapsed_ms`,
    /// `ticks_per_second` and `replay`. Counters in ticks become seconds at the variant's step,
    /// and products per hour count over the ticks the run made. Throws std::runtime_error for
    /// another number of fields, an unknown variant or a field that is not a number.
    std::vector<double> values(std::span<const std::string> fields) const;

  private:
    std::vector<std::string> variants_;
    std::vector<double> steps_per_second_;
};

/// What the runs of one variant give together, on every floor or on one.
struct ModeSummary {
    std::string mode;
    /// The floor's name as the experiment file writes it, for a summary per variant and floor;
    /// empty for one over every floor.
    std::string blueprint;
    std::size_t runs{};
    double completed_mean{};
    std::uint64_t completed_min{}, completed_max{};
    std::uint64_t contacts{}, contact_episodes{}, safety_stops{};
    /// Runs with at least one contact.
    std::size_t runs_with_contacts{};
    std::size_t stuck_at_end{};
    /// Simulated seconds, added up over the runs: mover-seconds in SAFETY STOP, pair-seconds in
    /// contact and mover-seconds waiting (MotionRun's `safety_stop_ticks`, `contact_ticks` and
    /// `waiting_ticks`, each divided by its variant's steps per second), so that variants at
    /// different steps compare.
    double safety_stop_seconds{}, contact_seconds{}, waiting_seconds{};
    std::uint64_t ticks{};
    /// The runs' own times added up, in seconds.
    double run_seconds{};
};

/// One summary per variant that has runs, in the experiment's order of variants; with
/// `per_floor`, one per variant and floor that have runs, the floors of a variant in the
/// experiment's order.
std::vector<ModeSummary> summarize_runs(const BenchAdapter &adapter,
                                        std::span<const kinetra::ExperimentRun> runs,
                                        std::span<const MotionRun> results, bool per_floor = false);

/// Writes `summary.csv`, a header and one line per summary; with `per_floor`, `floors.csv`,
/// which adds the `blueprint` column after `mode`.
void write_summary_csv(std::ostream &out, std::span<const ModeSummary> summaries, bool per_floor = false);

/// Writes the summary as an aligned table for a reader.
void write_summary_table(std::ostream &out, std::span<const ModeSummary> summaries);
} // namespace i4sim::test
