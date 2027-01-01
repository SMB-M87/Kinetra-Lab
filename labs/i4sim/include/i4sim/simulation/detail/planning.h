#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/per_tick_settings.h"

#include <kinetra/simulation/reservations.h>
#include <kinetra/simulation/roadmap.h>
#include <kinetra/simulation/state_text.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
enum class PlanCause : std::uint8_t { none, goal, left, retry, extend, displaced, rerouted };

struct PlanningCounts {
    std::uint64_t goals{}, goals_without_plan{};
    std::uint64_t plans{}, start_taken{}, goal_taken{}, no_route{};
    std::array<std::uint64_t, 7> by_cause{};
    std::uint64_t extend_failed{}, no_place_to_wait{};
    std::uint64_t start_tight{}, goal_tight{};
    std::uint64_t arrivals{};
    double planned_seconds{}, driven_seconds{}, error_seconds{};
};

struct MoverPlan {
    bool moving{}, planned{}, blocked{}, freed{}, start_tight{}, goal_tight{};
    Vec2 position, destination, half_extents;
    kinetra::PlanningShape shape;
    std::vector<kinetra::TrajectorySegment> segments, claimed;
    double given{}, tried{}, asked{}, free_at{};
    std::optional<double> promised;
    std::optional<Vec2> awaited;
};

struct PlanningTimes {
    double horizon{}, wait{}, interval{};
};

PlanningTimes planning_times(Vec2 cell, double speed);
double claimed_until(const MoverPlan &plan);
Vec2 planned_position(const MoverPlan &plan, double time);

struct PlanCheck {
    std::size_t conflicts{};
    std::vector<bool> can_wait;
};

class Planning {
  public:
    void update(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion, double now);
    void steer(Goals &goals);
    void hold(Fleet &fleet) const;
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, const FloorPlan &floor, const Fleet &fleet,
                       const PerTickSettings &motion, double now);
    bool waits_until_departure(std::size_t index) const;
    std::vector<std::size_t> waits_for(const Fleet &fleet, std::size_t index) const;

    std::span<const MoverPlan> plans() const { return plans_; }
    const kinetra::ReservationTable &reservations() const { return table_; }
    const PlanningTimes &times() const { return times_; }
    const PlanningCounts &counts() const { return counts_; }
    PlanCheck check(const Fleet &fleet) const;
    bool reachable(const Mover &mover, Vec2 from, Vec2 to);

  private:
    struct FloorRoadmap {
        Vec2 half_extents;
        std::vector<int> inside;
        kinetra::Roadmap roadmap;
        std::vector<std::vector<std::size_t>> cells;
        std::optional<kinetra::WeightedGrid> closed;
    };
    struct Trip {
        kinetra::Roadmap *roadmap;
        std::size_t start, goal, known;
    };

    void start(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion);
    void build(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion);
    void add_ways_out(FloorRoadmap &floor, Vec2 place) const;
    void add_ring(FloorRoadmap &floor, Vec2 center, Vec2 reach) const;
    std::vector<std::size_t> nodes_near(const FloorRoadmap &floor, Vec2 position) const;
    void close(const FloorPlan &floor);
    void reroute(const Fleet &fleet, double now);
    FloorRoadmap &roadmap_from(Vec2 half_extents, Vec2 from);
    Trip trip(Vec2 half_extents, Vec2 from, Vec2 to);
    std::optional<kinetra::PlannedRoute> route(const Trip &trip, const kinetra::ReservationTable &table,
                                               const kinetra::RouteRequest &request) const;
    double waits_until(double now) const;
    bool outlasted_its_claim(const MoverPlan &plan, double now) const;
    bool due(const MoverPlan &plan, double now) const;
    void watch(const Fleet &fleet, const PerTickSettings &motion, double now);
    void stand(const Fleet &fleet, std::size_t index, double now);
    bool end_where_it_can_wait(MoverPlan &plan, std::span<const kinetra::TrajectorySegment> way, double now,
                               const kinetra::ReservationFilter &others) const;
    kinetra::ReservationTable around_resting(const Fleet &fleet, std::size_t index,
                                             kinetra::ReservationTable table, double now) const;
    bool leads_on(const Fleet &fleet, std::size_t index, Vec2 place, double now);
    bool finds_a_way(const Fleet &fleet, const PerTickSettings &motion, std::size_t index,
                     const kinetra::ReservationTable &table, const kinetra::ReservationFilter &others,
                     double now);
    bool others_can_pass(const Fleet &fleet, const PerTickSettings &motion, std::size_t index, double now);
    bool end_where_it_leads_on(const Fleet &fleet, std::size_t index, double now,
                               const kinetra::ReservationFilter &others);
    std::size_t free_segments(const MoverPlan &plan, Vec2 position, double now,
                              const kinetra::ReservationFilter &others);
    void give_back(const Fleet &fleet, std::size_t index, double now);
    bool keep(const Fleet &fleet, std::size_t index, PlanCause cause, double now);
    bool plan(const Fleet &fleet, const PerTickSettings &motion, std::size_t index, double now);
    void invalidate(const Fleet &fleet, std::size_t index, double now);
    void release(std::size_t index, const MoverPlan &old, double now);
    void claim(std::size_t index);
    kinetra::ReservationFilter obstacles(const Fleet &fleet, std::size_t index, double now);
    bool gives_way(const Fleet &fleet, std::size_t other, std::size_t index) const;

    std::optional<kinetra::WeightedGrid> grid_;
    std::vector<int> closed_;
    std::vector<std::vector<int>> aisles_;
    std::vector<FloorRoadmap> roadmaps_, detours_;
    kinetra::ReservationSettings reservation_;
    kinetra::ReservationTable table_;
    PlanningTimes times_;
    float braking_{};
    std::vector<std::uint8_t> ignored_;
    std::vector<MoverPlan> plans_;
    std::vector<PlanCause> pending_;
    std::vector<std::optional<MoverPlan>> displaced_;
    ReservationMutation mutation_{};
    bool waits_parked_{};
    std::vector<float> node_margins_;
    PlanningCounts counts_;
    double now_{};
};
}
