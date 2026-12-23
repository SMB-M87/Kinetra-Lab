#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"

#include <kinetra/simulation/reservations.h>
#include <kinetra/simulation/roadmap.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
struct PlanningCounts {
    std::uint64_t goals{}, goals_without_plan{};
    std::uint64_t plans{}, start_taken{}, goal_taken{}, no_route{};
    std::uint64_t arrivals{};
    double planned_seconds{}, driven_seconds{}, error_seconds{};
};

struct MoverPlan {
    bool moving{}, planned{}, blocked{};
    Vec2 position, destination;
    kinetra::PlanningShape shape;
    std::vector<kinetra::TrajectorySegment> segments;
    double given{}, tried{};
    std::optional<double> promised;
};

class Planning {
  public:
    void update(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion, double now);

    std::span<const MoverPlan> plans() const { return plans_; }
    const PlanningCounts &counts() const { return counts_; }
    std::size_t conflicts() const;
    bool reachable(const Mover &mover, Vec2 from, Vec2 to);

  private:
    struct FloorRoadmap {
        Vec2 half_extents;
        kinetra::Roadmap roadmap;
        std::vector<std::vector<std::size_t>> cells;
    };
    struct Trip {
        const kinetra::Roadmap *roadmap;
        std::size_t start, goal;
    };

    void build(const FloorPlan &floor, const Fleet &fleet);
    Trip trip(Vec2 half_extents, Vec2 from, Vec2 to);
    void watch(const Fleet &fleet, const PerTickSettings &motion, double now);
    void stand(const Fleet &fleet, std::size_t index, double now);
    bool plan(const Fleet &fleet, const PerTickSettings &motion, std::size_t index, double now);
    void invalidate(const Fleet &fleet, std::size_t index, double now);
    kinetra::ReservationTable obstacles(const Fleet &fleet, std::size_t index, double now) const;

    std::optional<kinetra::WeightedGrid> grid_;
    std::vector<int> closed_;
    std::vector<FloorRoadmap> roadmaps_;
    kinetra::Roadmap extended_;
    kinetra::ReservationSettings reservation_;
    std::vector<MoverPlan> plans_;
    std::vector<bool> pending_;
    PlanningCounts counts_;
};
}
