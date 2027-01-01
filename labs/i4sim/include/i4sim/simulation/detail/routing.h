#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/weighted_grid.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
struct AnyShortcut {
    bool operator()(std::span<const kinetra::Vec2>) const { return true; }
};
template <class Shortcut = AnyShortcut> struct PassWithinReach {
    const kinetra::WeightedGrid &grid;
    kinetra::Vec2 half_extents;
    float reach;
    kinetra::RouteTies ties;
    Shortcut shortcut{};

    kinetra::Vec2 operator()(kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) const {
        while (route.size() > 1 && kinetra::distance(position, route.front()) < reach &&
               grid.clear(position, route[1], half_extents, ties) &&
               shortcut(std::span<const kinetra::Vec2>(route).subspan(1)))
            route.erase(route.begin());
        return route.front();
    }
};
template <class Shortcut>
PassWithinReach(const kinetra::WeightedGrid &, kinetra::Vec2, float, kinetra::RouteTies, Shortcut)
    -> PassWithinReach<Shortcut>;

kinetra::RouteTies route_ties(const MotionSettings &settings);

bool leg_open(const FloorPlan &floor, Vec2 position, std::span<const Vec2> remaining);

bool place_taken(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion, Vec2 place,
                 Vec2 half_extents, std::optional<std::size_t> mover = {});

bool goes_round_corners(const FloorPlan &floor, const Mover &mover, const PerTickSettings &motion,
                        Vec2 destination);
std::vector<Vec2> plan_route(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion,
                             std::size_t mover, Vec2 destination, bool require_departure = false);
std::vector<bool> stops_in_reach(const FloorPlan &floor, const Mover &mover, const PerTickSettings &motion,
                                 std::span<const Vec2> stops);

std::vector<Vec2> clearance_route(const FloorPlan &floor, const Mover &mover, Vec2 target,
                                  std::span<const kinetra::Body *const> obstacles, bool planning,
                                  kinetra::RouteTies ties = kinetra::RouteTies::index);

bool enclosed(const FloorPlan &floor, const Fleet &fleet, std::size_t mover, std::span<const Vec2> goals);
void recover_route(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::size_t mover);
}
