#pragma once
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

namespace i4sim::detail {
/// A temporary target that overrides a mover's route for one tick.
struct TrafficControl {
    /// Traffic zone that issued the control, or `passing_control` for a passing plan.
    std::size_t zone;
    /// Where the mover steers this tick, in millimeters.
    Vec2 target;
    /// Whether the mover should slow down to stop at `target`.
    bool arrival;
};
/// `TrafficControl::zone` of a control that a passing plan issued.
inline constexpr std::size_t passing_control = std::numeric_limits<std::size_t>::max();

/// Route-following counters of one mover.
struct RouteProgress {
    /// Ticks since the last replanning attempt.
    unsigned replan{};
    /// Ticks since the remaining route last shrank by a progress step.
    unsigned no_progress{};
    /// Shortest remaining route length seen since the route changed, in millimeters.
    float best_remaining{};
    /// Route recoveries since the last goal; lengthens the wait before the next one.
    unsigned route_recovery_attempts{};
    /// An invalidated make-way leg is braking in place until a checked return opens.
    bool make_way_braking{};
    /// The part of the mover's moves that its float position could not hold yet, in
    /// millimeters, which the next move takes along (`kinetra::advance`): under half the
    /// spacing of floats at the position on each axis. Zero after a stop, a contact or an
    /// arrival set the position.
    Vec2 carry{};
};

/// The movers and the per-mover data the components share. Every vector is indexed by
/// mover. `controls` and `stops` are rebuilt by traffic coordination in each tick and are
/// empty before the first one.
struct Fleet {
    /// All movers, in blueprint order.
    std::vector<Mover> movers;
    /// Same size and order as `movers`.
    std::vector<RouteProgress> progress;
    /// Temporary targets of this tick, from corridor recovery and passing plans.
    std::vector<std::optional<TrafficControl>> controls;
    /// Stop lines of this tick, before junctions, corridors and exit pockets.
    std::vector<std::vector<kinetra::Segment>> stops;
    /// Per mover: whether its parking place is enclosed, so that it cannot leave it while
    /// every other mover stands at its own parking place, as at an inner place of a parking
    /// block. Fixed at construction, from the blueprint.
    std::vector<bool> enclosed;
    /// The largest half extents over all movers, per axis.
    Vec2 max_half{};

    /// Whether mover `index` has an enclosed parking place; false for an index `enclosed`
    /// does not cover, as in a fleet a test assembles.
    bool parks_enclosed(std::size_t index) const { return index < enclosed.size() && enclosed[index]; }
    /// Index of `mover`, which must be an element of `movers`.
    std::size_t index(const Mover &mover) const { return std::size_t(&mover - movers.data()); }

    /// Automatic parking returns temporarily staged outside active departure routes.
    std::size_t parking_waiting() const {
        return count([](const Mover &m) { return m.goal_source == GoalKind::parking_staging; });
    }
    /// Movers stopped before a junction in the last tick.
    std::size_t junction_waiting() const {
        return count([](const Mover &m) { return m.coordination.junction_waiting; });
    }
    /// Movers stopped in the last tick because the exit space behind a junction or corridor
    /// was not free.
    std::size_t exit_waiting() const {
        return count([](const Mover &m) { return m.coordination.exit_waiting; });
    }
    /// Movers stopped before or held in a corridor in the last tick.
    std::size_t corridor_waiting() const {
        return count([](const Mover &m) { return m.coordination.corridor_waiting; });
    }

  private:
    /// Movers for which `holds` is true.
    template <class Predicate> std::size_t count(Predicate holds) const {
        return std::size_t(std::count_if(movers.begin(), movers.end(), holds));
    }
};
} // namespace i4sim::detail
