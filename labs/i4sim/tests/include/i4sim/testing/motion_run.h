#pragma once
// One headless run under one motion configuration and what it counts, shared by the motion
// benchmark and the sweep, so both report a run by the same definitions.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/log.h>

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
/// What a run does besides its ticks.
struct MotionRunOptions {
    /// Ticks to run at most.
    std::uint64_t ticks{};
    /// Ticks left out of throughput and waiting, so that they measure a filled factory (D5):
    /// the measured time starts after this many ticks.
    std::uint64_t warmup_ticks{};
    /// Keep the event log in the result.
    bool keep_events{};
    /// Check i4sim's invariants after every tick (InvariantChecker); off for timing alone.
    bool check_invariants{};
    /// The run's log, or null: after every tick its time, and the tick's events as
    /// `i4sim.events` (i4sim::log_entry()).
    kinetra::Log *log{};
};

/// The outcome of one run: the benchmark's columns but the floor and the seed.
struct MotionRun {
    std::uint64_t completed{}, contacts{}, contact_ticks{};
    /// Summed changes in commanded acceleration, millimeters per step squared.
    double acceleration_change{};
    std::size_t stuck_movers{}, stuck_at_end{};
    std::size_t passing_plans{}, passing_cancelled{}, passing_contacts{}, contact_episodes{};
    std::uint64_t safety_stops{}, safety_stop_ticks{};
    /// Ticks run: fewer than asked when the blueprint's time cap ends the run first.
    std::uint64_t ticks{};
    /// SAFETY STOP's every cut, in mover-ticks, and those of a negligible length
    /// (`MotionStep::safety_cuts()`).
    std::uint64_t safety_cuts{}, negligible_cuts{};
    /// The causes of #245's baseline, in mover- and pair-ticks: of `safety_stop_ticks`, those a
    /// border cut and those after an infeasible solve of the mover's reciprocal avoidance
    /// (`MotionStep::border_safety_stop_ticks()`); of `contact_ticks`, those of a mover with a
    /// border; and the mover-ticks whose reciprocal avoidance was infeasible
    /// (`MotionStep::infeasible_solves()`).
    std::uint64_t border_stop_ticks{}, infeasible_stop_ticks{}, border_contact_ticks{}, infeasible_solves{};
    /// Mover-ticks in which guaranteed avoidance had a pair outside the guarantee
    /// (`MotionStep::unguarded_solves()`); zero without it.
    std::uint64_t unguarded_solves{};
    /// Ticks run after the warm-up, and over them: products completed per simulated hour,
    /// zero without such ticks; mover-seconds waiting by displacement
    /// (`FlowMetrics::waiting_by_displacement()`); and mover-seconds with an active goal.
    std::uint64_t measured_ticks{};
    double products_per_hour{}, waiting_seconds{}, active_goal_seconds{};
    /// Violations of each invariant, in the order of `invariants` (InvariantChecker), and the
    /// first one's tick and description; zero and empty when they were not checked.
    std::array<std::uint64_t, 3> violations{};
    std::optional<std::uint64_t> first_violation_tick;
    std::string first_violation;
    /// Wall-clock time of the ticks, the flow metrics, the acceleration sum and the invariant
    /// checks, in seconds.
    double seconds{};
    /// The event log, only when the run was asked to keep it.
    std::vector<SimulationEvent> events;
};

/// Runs `blueprint` with `seed` under `settings` as `options` ask, with the event log recorded,
/// which the passing and contact counts read. Throws what `Simulation` and
/// `configure_motion()` throw for invalid input. Thread-safe for distinct calls: a run shares
/// no state with another.
MotionRun run_motion(Blueprint blueprint, std::uint32_t seed, const MotionSettings &settings,
                     const MotionRunOptions &options);

/// Ticks per second of a run, rounded; 0 for a run that took no measurable time.
long long ticks_per_second(const MotionRun &run);

/// Writes `field` as one CSV field, quoted when it holds a comma, a quote or a line break.
void write_csv_field(std::ostream &out, std::string_view field);

/// Writes every recorded event of one run as CSV, so a contact or a passing plan can be
/// replayed from its blueprint, seed and tick. Throws std::runtime_error when the file cannot
/// be written.
void write_events(const std::filesystem::path &file, std::span<const SimulationEvent> events);
} // namespace i4sim::test
