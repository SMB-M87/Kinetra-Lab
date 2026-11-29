#pragma once
// One headless run under one motion configuration and what it counts, shared by the motion
// benchmark and the sweep, so both report a run by the same definitions.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/simulation.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <span>
#include <string_view>
#include <vector>

namespace i4sim::test {
/// The outcome of one run: the benchmark's columns but the floor and the seed.
struct MotionRun {
    std::uint64_t completed{}, contacts{}, contact_ticks{};
    /// Summed changes in commanded acceleration, millimeters per tick squared.
    double acceleration_change{};
    std::uint64_t waiting_ticks{};
    std::size_t stuck_movers{}, stuck_at_end{};
    std::size_t passing_plans{}, passing_cancelled{}, passing_contacts{}, contact_episodes{};
    std::uint64_t safety_stops{}, safety_stop_ticks{};
    /// Ticks run: fewer than asked when the blueprint's tick cap ends the run first.
    std::uint64_t ticks{};
    /// Wall-clock time of the ticks, the flow metrics and the acceleration sum, in seconds.
    double seconds{};
    /// The event log, only when the run was asked to keep it.
    std::vector<SimulationEvent> events;
};

/// Runs `blueprint` with `seed` under `settings` for at most `ticks` ticks, with the event log
/// recorded, which the passing and contact counts read. Keeps the log in the result when
/// `keep_events`. Throws what `Simulation` and `configure_motion()` throw for invalid input.
/// Thread-safe for distinct calls: a run shares no state with another.
MotionRun run_motion(Blueprint blueprint, std::uint32_t seed, const MotionSettings &settings,
                     std::uint64_t ticks, bool keep_events);

/// Ticks per second of a run, rounded; 0 for a run that took no measurable time.
long long ticks_per_second(const MotionRun &run);

/// Writes `field` as one CSV field, quoted when it holds a comma, a quote or a line break.
void write_csv_field(std::ostream &out, std::string_view field);

/// Writes every recorded event of one run as CSV, so a contact or a passing plan can be
/// replayed from its blueprint, seed and tick. Throws std::runtime_error when the file cannot
/// be written.
void write_events(const std::filesystem::path &file, std::span<const SimulationEvent> events);
} // namespace i4sim::test
