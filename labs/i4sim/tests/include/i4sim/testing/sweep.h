#pragma once
// A sweep: modes × floors × seeds of headless runs, read from a sweep file, run on a pool of
// threads, and written as one table per run and one per mode, which a later sweep can be
// compared with. The program kinetra_i4sim_sweep is a thin layer over these functions.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/motion_run.h"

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
/// A named motion configuration of a sweep.
struct SweepMode {
    /// Letters, digits, `-` and `_`.
    std::string name;
    MotionSettings settings;
};

/// A floor of a sweep: its name as the sweep file writes it, and the blueprint it names.
struct SweepFloor {
    std::string name;
    std::filesystem::path path;
    Blueprint blueprint;
};

/// A sweep file, read and checked: every combination of its modes, floors and seeds is a run.
struct Sweep {
    std::string description;
    /// Simulated seconds per run, positive; see sweep_ticks().
    double seconds{};
    /// The wall time the whole sweep should take, in seconds; reported against, never enforced.
    std::optional<double> budget_seconds;
    std::vector<SweepFloor> floors;
    std::vector<std::uint32_t> seeds;
    std::vector<SweepMode> modes;
};

/// One run of a sweep, by index into its modes and floors, and its seed.
struct SweepRun {
    std::size_t mode{}, floor{};
    std::uint32_t seed{};
};

/// Ticks a run of `mode` takes to simulate `sweep.seconds` at its step, rounded up: at the
/// default 200 steps per second, 250 seconds are 50,000 ticks.
std::uint64_t sweep_ticks(const Sweep &sweep, const SweepMode &mode);

/// Reads a sweep file's JSON text: `seconds`, `blueprints`, `seeds` and `modes`, and optionally
/// `description` and `budgetSeconds`. A floor is a catalog name (`3840x2400`), the test
/// fixture `test-environment`, or a path ending in `.json`, relative to `base`. A mode is a
/// motion object as a scenario writes it (see parse_motion_settings()). Loads every floor's
/// blueprint. Throws std::runtime_error naming the problem: an unknown property, a wrong
/// type, no floors, seeds or modes, a duplicate floor, seed or mode, a bad mode name, seconds
/// that are not positive or that some mode would run for more than 100,000,000 ticks, or a
/// blueprint that does not load.
Sweep parse_sweep(std::string_view text, const std::filesystem::path &base);

/// parse_sweep() of the file at `path`, relative to its directory; errors name the file.
Sweep load_sweep(const std::filesystem::path &path);

/// Which runs of a sweep to run: every one when a list is empty, otherwise those whose mode,
/// floor and seed are all in the lists.
struct SweepFilter {
    std::vector<std::string> modes, floors;
    std::vector<std::uint32_t> seeds;
    bool empty() const { return modes.empty() && floors.empty() && seeds.empty(); }
};

/// The runs of `sweep` that `filter` selects, in the order mode, floor, seed. Throws
/// std::runtime_error for a filter value the sweep does not have.
std::vector<SweepRun> sweep_runs(const Sweep &sweep, const SweepFilter &filter = {});

/// Runs `runs` of `sweep` on `jobs` threads (at least one), each run its own Simulation, and
/// returns their results in the order of `runs`, whatever thread finished first. With
/// `events`, each run's event log is written to `events / mode / (floor-seed.csv)` by the
/// thread that ran it and not kept. Rethrows the exception of the first run, in that order,
/// that threw, after every thread has stopped.
std::vector<MotionRun> run_sweep(const Sweep &sweep, std::span<const SweepRun> runs, unsigned jobs,
                                 const std::optional<std::filesystem::path> &events = std::nullopt);

/// The event log file of `run` under an events directory.
std::filesystem::path sweep_event_file(const Sweep &sweep, const SweepRun &run);

/// Writes `runs.csv`: a header and one line per run, with the command that repeats it alone
/// (`program sweep_file --mode M --floor F --seed S`).
void write_sweep_runs(std::ostream &out, const Sweep &sweep, std::span<const SweepRun> runs,
                      std::span<const MotionRun> results, std::string_view program,
                      std::string_view sweep_file);

/// What the runs of one mode give together, on every floor or on one.
struct ModeSummary {
    std::string mode;
    /// The floor's name as the sweep file writes it, for a summary per mode and floor; empty
    /// for one over every floor.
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
    /// `waiting_ticks`, each divided by its mode's steps per second), so that modes at
    /// different steps compare.
    double safety_stop_seconds{}, contact_seconds{}, waiting_seconds{};
    std::uint64_t ticks{};
    /// The runs' own times added up, in seconds.
    double run_seconds{};
};

/// One summary per mode that has runs, in the sweep's order of modes; with `per_floor`, one per
/// mode and floor that have runs, the floors of a mode in the sweep's order.
std::vector<ModeSummary> summarize_sweep(const Sweep &sweep, std::span<const SweepRun> runs,
                                         std::span<const MotionRun> results, bool per_floor = false);

/// Writes `summary.csv`, a header and one line per summary; with `per_floor`, `floors.csv`,
/// which adds the `blueprint` column after `mode`.
void write_sweep_summary_csv(std::ostream &out, std::span<const ModeSummary> summaries,
                             bool per_floor = false);

/// Writes the summary as an aligned table for a reader.
void write_sweep_summary_table(std::ostream &out, std::span<const ModeSummary> summaries);

/// Compares an earlier sweep's `runs.csv` text with this sweep's, run by run, keyed by mode,
/// blueprint and seed: every column but `elapsed_ms`, `ticks_per_second` and `replay` must be
/// equal. Returns one line per difference: a column that differs, a run missing from the
/// earlier sweep, and, when `whole`, a run of the earlier sweep that this one did not run.
/// Throws std::runtime_error when a header does not match or a line has the wrong number of
/// fields.
std::vector<std::string> compare_sweep_runs(std::string_view earlier, std::string_view current, bool whole);

/// The text of `recording.csv`: what a sweep with event logs gives whatever machine ran it, small
/// enough to commit, so that a later sweep is compared with it without the earlier sweep's
/// output. A header and one line per run: the columns of `runs_csv` (this sweep's `runs.csv`
/// text, for `runs`) that compare_sweep_runs() compares, then `events`, the number of events in
/// the run's log under `events`, and `event_log`, a 64-bit FNV-1a fingerprint of that file's
/// bytes without carriage returns, in sixteen hexadecimal digits. Throws std::runtime_error
/// when `runs_csv` is not this sweep's or a log cannot be read.
std::string sweep_recording(std::string_view runs_csv, const Sweep &sweep, std::span<const SweepRun> runs,
                            const std::filesystem::path &events);

/// Compares a recording with this sweep's, run by run, as compare_sweep_runs() does, in every
/// column: one line per column that differs, per run missing from the recording, and, when
/// `whole`, per run of the recording that this sweep did not run. Throws std::runtime_error
/// when a header does not match or a line has the wrong number of fields.
std::vector<std::string> compare_sweep_recording(std::string_view recorded, std::string_view current,
                                                 bool whole);

/// Compares the event logs of `runs` under two events directories byte for byte; one line
/// per log that differs or is missing in either.
std::vector<std::string> compare_sweep_events(const Sweep &sweep, std::span<const SweepRun> runs,
                                              const std::filesystem::path &earlier,
                                              const std::filesystem::path &current);
} // namespace i4sim::test
