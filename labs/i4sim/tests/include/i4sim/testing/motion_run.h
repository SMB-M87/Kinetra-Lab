#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/planning_metrics.h"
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
struct MotionRunOptions {
    std::uint64_t ticks{};
    std::uint64_t warmup_ticks{};
    bool keep_events{};
    bool check_invariants{};
    kinetra::Log *log{};
    std::vector<ScenarioDisruption> disruptions{};
    bool plan_only{};
};

struct PlanOnlyRun {
    detail::PlanningCounts counts;
    std::uint64_t conflicts{}, ends_taken{};

    void add(const detail::PlanCheck &check, std::span<const detail::MoverPlan> plans, double now);
};

struct PlanningRun {
    double longest_standstill{};
    StandstillCount cycles, seals;
    std::array<double, wait_cause_count> waiting_seconds{};
    std::uint64_t replans{}, route_recoveries{}, corridor_recoveries{}, right_of_ways{}, make_ways{},
        stranded{}, passing_timeouts{}, departures{};
    std::uint64_t products{};
    double empty_travel{};
};

struct MotionRun {
    std::uint64_t completed{}, contacts{}, contact_ticks{};
    double acceleration_change{};
    std::size_t stuck_movers{}, stuck_at_end{};
    std::size_t passing_plans{}, passing_cancelled{}, passing_contacts{}, contact_episodes{};
    std::uint64_t safety_stops{}, safety_stop_ticks{};
    std::uint64_t ticks{};
    std::uint64_t safety_cuts{}, negligible_cuts{};
    std::uint64_t border_stop_ticks{}, infeasible_stop_ticks{}, border_contact_ticks{}, infeasible_solves{};
    std::uint64_t unguarded_solves{};
    std::uint64_t measured_ticks{};
    double products_per_hour{}, waiting_seconds{}, active_goal_seconds{};
    PlanningRun planning;
    std::array<std::uint64_t, 3> violations{};
    std::optional<std::uint64_t> first_violation_tick;
    std::string first_violation;
    double seconds{};
    std::vector<SimulationEvent> events;
    std::size_t disruptions{};
    double turning_per_meter{}, peak_curvature{}, path_length_ratio{};
    std::uint64_t measured_legs{}, smoothing_fallbacks{};
    PlanOnlyRun plan_only;
};

MotionRun run_motion(Blueprint blueprint, std::uint32_t seed, const MotionSettings &settings,
                     const MotionRunOptions &options);

long long ticks_per_second(const MotionRun &run);

void write_csv_field(std::ostream &out, std::string_view field);

void write_events(const std::filesystem::path &file, std::span<const SimulationEvent> events);
}
