#pragma once
// i4sim's adapter for kinetra_bench (tools/bench): an experiment's scenarios are floors, its
// variants motion configurations, and a run is run_motion() of one floor, seed and variant for
// the experiment's simulated seconds. kinetra_bench reads the experiment file, runs the matrix on
// Kinetra's runner and writes the tables; this adapter gives what only i4sim knows: the floors,
// the variants' settings, one run, its columns, its event log and the summary per variant.
//
// runs.csv keeps the columns of the sweep this adapter replaced, `mode` and `blueprint` for the
// variant and the scenario among them, and adds i4sim's new metrics and invariant counts after
// them (#243, step 7), so that a recording made before them still compares in its columns.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/motion_run.h"
#include "i4sim/testing/transform.h"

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
/// A variant of an experiment: a named motion configuration, and the transformation of every
/// floor it runs on, for the metamorphic relations (#243, step 11).
struct BenchVariant {
    /// Letters, digits, `-` and `_`.
    std::string name;
    MotionSettings settings;
    /// The identity unless the variant's object has a `transform` (parse_variant_transform()).
    VariantTransform transform;
};

/// The switches of a variant from its `numerics` object as JSON text (NumericsSettings): every
/// switch it names is turned on or off, the others keep their defaults. None is open since the
/// numerical foundation turned its own on and removed them (#244), so only an empty object
/// passes. Throws std::runtime_error naming `context` for text that is no JSON object or a
/// property that names no switch.
NumericsSettings parse_numerics_settings(const std::string &json, const std::string &context);

/// The switches of a variant from its `geometry` object as JSON text (GeometrySettings, #245):
/// `exactPredicates` and `guaranteedAvoidance`, each a boolean that turns its switch on or off; the others
/// keep their defaults, off. Throws std::runtime_error naming `context` for text that is no JSON object, a
/// property that names no switch, or a value that is no boolean.
GeometrySettings parse_geometry_settings(const std::string &json, const std::string &context);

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

    /// The compared columns of runs.csv, the key first. After `ticks`: SAFETY STOP's every cut
    /// and its negligible ones (mover-ticks); over the time after the warm-up, products per
    /// simulated hour, mover-seconds waiting by displacement and mover-seconds with an active
    /// goal; the violations of each invariant (see Invariant) and the first one's tick, empty
    /// without one. Last, the causes of #245's baseline (step 2), in ticks: of `safety_stop_ticks`
    /// those a border cut and those after an infeasible solve of reciprocal avoidance, of
    /// `contact_ticks` those with a border, and the mover-ticks with an infeasible solve; and the
    /// mover-ticks in which guaranteed avoidance had a pair outside the guarantee (step 6).
    static constexpr std::string_view columns =
        "mode,blueprint,seed,completed,contacts,contact_ticks,acceleration_change,stuck_movers,"
        "stuck_at_end,passing_plans,passing_cancelled,passing_contacts,contact_episodes,safety_stops,"
        "safety_stop_ticks,ticks,safety_cuts,negligible_cuts,products_per_hour,waiting_mover_s,"
        "active_goal_mover_s,overlap_violations,motion_violations,conservation_violations,"
        "first_violation_tick,border_stop_ticks,infeasible_stop_ticks,border_contact_ticks,"
        "infeasible_solves,unguarded_solves";

    /// Loads the floor of every scenario of `experiment` and reads the motion settings of every
    /// variant from `variant_settings`, the JSON object of each, parallel to
    /// `experiment.variants`, as a scenario writes `motion` (see parse_motion_settings()), but
    /// for an optional `transform` object, which turns, moves or relabels the floor of each of
    /// the variant's runs (parse_variant_transform(); a shuffle draws from the run's seed), and
    /// an optional `numerics` object, the switches of a behavior change under study
    /// (parse_numerics_settings()), and an optional `geometry` object, the switches of #245's
    /// plan (parse_geometry_settings()). A
    /// floor is a catalog name (`3840x2400`), the test fixture `test-environment`, or a path
    /// ending in `.json`, relative to `base`. Each run simulates `seconds` at its variant's step
    /// (see ticks()), and measures throughput and waiting after its first `warmup_seconds`,
    /// at least zero and less than `seconds`. Every run checks the invariants after every tick.
    /// Throws std::runtime_error naming the problem: invalid settings, two floors whose files
    /// share a name in any case (their event logs would be one file), a blueprint that does
    /// not load, a transform that does not apply to some floor (transformed()), a warm-up
    /// outside its range, or seconds that would give some variant more than 100,000,000 ticks.
    BenchAdapter(const kinetra::Experiment &experiment, std::span<const std::string> variant_settings,
                 double seconds, const std::filesystem::path &base, double warmup_seconds = 0);

    const std::vector<BenchVariant> &variants() const { return variants_; }
    const std::vector<BenchFloor> &floors() const { return floors_; }
    double seconds() const { return seconds_; }
    double warmup_seconds() const { return warmup_seconds_; }

    /// Ticks a run of `variant` takes to simulate seconds() at its step, rounded up: at the
    /// default 200 steps per second, 250 seconds are 50,000 ticks.
    std::uint64_t ticks(const BenchVariant &variant) const;
    /// Ticks of the warm-up of a run of `variant`, rounded up as ticks().
    std::uint64_t warmup_ticks(const BenchVariant &variant) const;

    /// Runs `run` (indices into variants() and floors(), and its seed) with run_motion(), on its
    /// floor transformed as its variant says, and
    /// writes its event log to `event_log` when given, which the result then does not keep.
    /// With a `log`, every tick's events also go there (MotionRunOptions::log). Throws what
    /// run_motion() and write_events() throw.
    MotionRun run(const kinetra::ExperimentRun &run, const std::optional<std::filesystem::path> &event_log,
                  kinetra::Log *log = nullptr) const;

    /// Writes the result columns of `result`, those of `columns` after the key, comma-separated.
    void write_values(std::ostream &out, const MotionRun &result) const;

    /// What of `result` violates an invariant, for a reader: the count of each invariant
    /// violated and the first violation; none for a run without one. kinetra_bench fails such
    /// a run.
    std::optional<std::string> violation(const MotionRun &result) const;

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
    double seconds_{}, warmup_seconds_{};
};

/// i4sim's metrics and objective for kinetra_bench's paired comparison, read from runs.csv, so
/// that two outputs compare without running anything. Built from the variants' settings alone,
/// without loading a floor. Thread-safe once built.
///
/// The objective is the design's (#243): tier 1 counts the contacts steering made or would have
/// made, SAFETY STOP's cuts above `negligible_cut_mm_s` among them (not D6's every cut: settled
/// with the user on 2026-12-03), tier 2 throughput and tier 3 waiting by displacement per
/// mover-hour with an active goal, both after the warm-up (D5, D7).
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
        // each cut is a tick in which steering would have let a mover touch. A negligible cut
        // (at most `negligible_cut_mm_s`) is a mover flush with a neighbor or border that
        // rounding puts a hair inside the gap, and does not count. With SAFETY STOP off the
        // cuts are zero and the contacts count. In simulated time, mover- and pair-seconds at the
        // variant's step, so that steps compare (settled with the user on 2026-12-04): a cut
        // that lasts as long counts eight times the ticks at 1600 steps per second as at 200,
        // while within one step seconds are the ticks times a constant and judge alike.
        Metric{"steering_contact_s",
               "SAFETY STOP cuts that are not negligible, and contacts, in mover- and pair-seconds", true,
               false, true},
        Metric{"products_per_hour", "products per simulated hour", false, true, false},
        Metric{"waiting_s_per_goal_h", "mover-seconds waiting per mover-hour with a goal", true, false,
               false},
        Metric{"waiting_mover_s", "mover-seconds waiting, by displacement", true, false, false},
        Metric{"invariant_violations", "invariant violations", true, false, true},
        Metric{"contacts", "contacts", true, false, true},
        Metric{"safety_cuts", "SAFETY STOP cuts, in mover-ticks", true, false, true},
        Metric{"negligible_cuts", "SAFETY STOP cuts of a negligible length, in mover-ticks", true, false,
               true},
        Metric{"safety_stops", "SAFETY STOP stops", true, false, true},
        Metric{"safety_stop_mover_s", "mover-seconds in SAFETY STOP", true, false, false},
        Metric{"contact_pair_s", "pair-seconds in contact", true, false, true},
        Metric{"contact_episodes", "contact episodes", true, false, true},
        Metric{"stuck_at_end", "movers stuck at the end", true, false, true},
        Metric{"acceleration_change", "summed change in acceleration, mm per step squared", true, false,
               false},
        Metric{"ticks_per_second", "ticks per wall-clock second", false, true, false},
        // The causes of tier 1 (#245, step 2), in mover- and pair-seconds at the variant's step.
        Metric{"pair_stop_mover_s", "mover-seconds in SAFETY STOP that a neighbor cut", true, false, false},
        Metric{"border_stop_mover_s", "mover-seconds in SAFETY STOP that a border cut", true, false, false},
        Metric{"infeasible_stop_mover_s",
               "mover-seconds in SAFETY STOP after an infeasible solve of reciprocal avoidance", true, false,
               false},
        Metric{"pair_contact_s", "pair-seconds in contact between two movers", true, false, true},
        Metric{"border_contact_s", "pair-seconds in contact between a mover and a border", true, false, true},
        Metric{"infeasible_solve_mover_s", "mover-seconds with an infeasible solve of reciprocal avoidance",
               true, false, false},
        Metric{"unguarded_solve_mover_s", "mover-seconds with a pair outside the guarantee", true, false,
               false},
    };
    /// Lexicographic, with the design's margins (D4): none on contacts, 1 % on throughput and
    /// 5 % on waiting.
    static constexpr std::array objective{
        Tier{"steering_contact_s", 0},
        Tier{"products_per_hour", 0.01},
        Tier{"waiting_s_per_goal_h", 0.05},
    };

    /// Reads the steps per second of every variant from `variant_settings`, parallel to
    /// `variants`, as BenchAdapter does, leaving out a `transform`. Throws std::runtime_error as
    /// parse_motion_settings().
    BenchMetrics(std::span<const std::string> variants, std::span<const std::string> variant_settings);

    /// The value of every metric, in the order of `metrics`, of one line of runs.csv: `fields`
    /// holds its fields under BenchAdapter::columns and the timing columns `elapsed_ms`,
    /// `ticks_per_second` and `replay`. Counters in ticks become seconds at the variant's step,
    /// tier 1's among them; products per hour and waiting by displacement are the run's own, after
    /// its warm-up.
    /// Throws std::runtime_error for another number of fields, an unknown variant or a field
    /// that is not a number.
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
    /// SAFETY STOP's every cut, in mover-ticks, and the invariant violations, added up.
    std::uint64_t safety_cuts{}, violations{};
    /// The mean over the runs of products per hour after the warm-up, and the mover-seconds
    /// waiting by displacement after it, added up.
    double products_per_hour_mean{}, waiting_displacement_seconds{};
    /// Simulated seconds, added up over the runs: mover-seconds in SAFETY STOP and pair-seconds
    /// in contact (MotionRun's `safety_stop_ticks` and `contact_ticks`, each divided by its
    /// variant's steps per second), so that variants at different steps compare.
    double safety_stop_seconds{}, contact_seconds{};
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
