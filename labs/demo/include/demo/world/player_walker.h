#pragma once

#include "demo/input/player_control.h"
#include "demo/world/route.h"

#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/state_text.h>

#include <optional>
#include <span>

namespace demo {

/// The player's walk to a clicked point, around a kinetra::RouteFollower: its goal is the
/// end of the first route and stays there, the route is planned again every two seconds
/// and after invalidate(), a plan that finds none drops the route, and the player arrives
/// within 0.4 units of the goal. Player input ends the walk. Distances are world units,
/// times seconds. A value type.
class PlayerWalker {
  public:
    /// The settings of the walk, as the class describes them.
    static constexpr kinetra::RouteFollowerSettings settings{2, 0.4f, kinetra::ReplanGoal::kept,
                                                             kinetra::FailedReplan::drops_route};

    /// A walker whose arrival distance and route lookahead are times `length_scale`, the
    /// simulation's.
    explicit PlayerWalker(float length_scale = 1)
        : length_scale_(length_scale), walk_{scaled(settings, length_scale)} {}

    /// Waypoints of the route; empty while the player has no goal.
    std::span<const kinetra::Vec2> route() const { return walk_.route(); }
    /// Where the player walks to, if anywhere.
    std::optional<kinetra::Vec2> goal() const { return walk_.goal(); }
    /// Whether the player walks.
    bool walking() const { return walk_.following(); }

    /// Plans a route from `from` to `destination` over `navigation`, or to the nearest
    /// reachable point when it is occupied. Returns false, ending the walk, when no route
    /// exists or `destination` is not finite.
    bool walk_to(kinetra::Vec2 from, kinetra::Vec2 destination, const kinetra::Navigation &navigation);
    /// walk_to() whose route is planned as `planning` asks (#247).
    bool walk_to(kinetra::Vec2 from, kinetra::Vec2 destination, const RoutePlanning &planning);
    /// Ends the walk.
    void stop() { walk_.stop(); }
    /// Plans the route again at the next advance(), for a navigation that changed.
    void invalidate() { walk_.invalidate(); }
    /// Moves the goal and the route by `offset`, for a simulation whose origin moved; the
    /// replan time stays (kinetra::RouteFollower::translate()).
    void translate(kinetra::Vec2 offset) { walk_.translate(offset); }
    /// Ends the walk when `control` moves or turns the player: input takes over.
    void yield_to(const PlayerControl &control);
    /// Counts `dt` seconds down, plans again when due, and returns the point to steer the
    /// player at `position` toward. Call it only while walking().
    kinetra::Vec2 advance(kinetra::Vec2 position, float dt, const kinetra::Navigation &navigation);
    /// advance() whose route is planned and followed as `planning` asks (#247).
    kinetra::Vec2 advance(kinetra::Vec2 position, float dt, const RoutePlanning &planning);
    /// Ends the walk when the player at `position` reached the goal; called after the
    /// player steered in the tick.
    void arrive(kinetra::Vec2 position) { walk_.arrive(position); }

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    /// The walk; follows nothing while the player does not walk.
    float length_scale_;
    kinetra::RouteFollower walk_;
};
} // namespace demo
