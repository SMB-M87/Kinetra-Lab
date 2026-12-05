#pragma once
// The contexts of a motion tick: what its systems, and the steps of one mover in it, read and
// hand each other. Private to the i4sim library.
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/production.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/right_of_way.h>
#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
/// The context of one motion tick, which the systems of `MotionStep`'s pipeline run on: the
/// simulation's components for this tick, and what a system hands the systems after it. Made
/// anew for every tick. Each handed-over span or pointer points into the system that wrote it
/// and is valid until that system runs again, so the context must not outlive its tick.
struct MotionTick {
    /// The goal view of this tick: floor, fleet, traffic, passing, event log, the motion
    /// settings at their step and the tick's number.
    Goals &goals;
    /// Production, which takes each product's travelled distance.
    Production &production;

    /// From `PrepareRoutes`: whether every mover's route was followed before coordination, so
    /// that no mover follows its route again in its own step.
    bool routes_prepared{};
    /// From `RightOfWayAdapter`: RIGHT OF WAY while it may hold a grant, null otherwise, as
    /// with the setting off.
    const kinetra::RightOfWay *right_of_way{};
    /// From `RightOfWayAdapter`: per mover, the direction in which it clears the leg of a
    /// head-on holder that RIGHT OF WAY names it for; no direction for a mover that yields to
    /// none, and empty while RIGHT OF WAY is off.
    std::span<const std::optional<Vec2>> clearing{};

    /// From `SnapshotBodies`: every mover's body before any mover moves, by mover index, its
    /// bounds, and the spatial index over those bounds.
    std::span<const kinetra::Body> snapshot{};
    std::span<const kinetra::Aabb> boxes{};
    const kinetra::SpatialGrid *index{};
    /// From `SnapshotBodies`: under guaranteed avoidance, the farthest that any mover's
    /// guarantee bounds (kinetra::guarantee_bounds()) reach from its center along an axis, so
    /// that a neighbor query that reaches its own bounds and this much farther finds every mover
    /// the guarantee needs; zero otherwise.
    float guarantee_reach{};

    /// Whether mover `mover` holds the right of way in this tick.
    bool holds_right_of_way(std::size_t mover) const { return right_of_way && right_of_way->granted(mover); }
};

/// What one mover steers around: nearby movers from the snapshot and their indices, the same
/// movers as avoidance agents (Reciprocal only), and nearby borders followed by its stop lines;
/// `border_ids` index `Simulation::floor_plan().borders()` for the first entries of `edges`.
struct Surroundings {
    std::vector<kinetra::ValidBody> neighbors;
    std::vector<std::size_t> neighbor_ids;
    /// Per neighbor, where it heads: its route's next waypoint, else its destination; a mover
    /// that does not move heads nowhere but where it stands. Parallel to `neighbors`.
    std::vector<Vec2> neighbor_goals;
    std::vector<kinetra::AvoidanceAgent> agents;
    std::vector<kinetra::Segment> edges;
    std::vector<std::size_t> border_ids;
    /// Half the side of the square in which movers were taken, and the distance within
    /// which borders were.
    float reach{}, border_limit{};
};

/// The context of one mover's step in a motion tick: the tick, the mover, and what a step
/// hands the steps after it. Made anew for every mover that moves in a tick.
struct MoverStep {
    /// The tick the mover moves in.
    MotionTick &tick;
    /// The mover, by its index in the fleet.
    std::size_t mover;

    /// What the mover steers around, and what its move must keep clear of. Valid until the
    /// next mover's step.
    const Surroundings *around{};
    /// Where the mover steers in this tick, in millimeters, and whether it slows down to stop
    /// there.
    Vec2 target{};
    bool arrival{};
    /// Whether something other than its route chose the target: a traffic control or a
    /// make-way stop. Such a mover does not arrive at its destination in this tick.
    bool controlled{};
    /// From `MoverSteering`: whether the mover's reciprocal avoidance found no velocity that
    /// satisfies every constraint in this tick (`kinetra::AvoidanceResult::feasible` false), so
    /// that `SafetyStop` can tell a cut that followed such a solve.
    bool infeasible{};
    /// From `SafetyStop`: whether SAFETY STOP guarded the move of this step.
    bool safety_stopped{};
};
} // namespace i4sim::detail
