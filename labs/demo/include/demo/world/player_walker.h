#pragma once

#include "demo/input/player_control.h"
#include "demo/world/route.h"

#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/state_text.h>

#include <optional>
#include <span>

namespace demo {

class PlayerWalker {
  public:
    static constexpr kinetra::RouteFollowerSettings settings{2, 0.4f, kinetra::ReplanGoal::kept,
                                                             kinetra::FailedReplan::drops_route};

    explicit PlayerWalker(float length_scale = 1)
        : length_scale_(length_scale), walk_{scaled(settings, length_scale)} {}

    std::span<const kinetra::Vec2> route() const { return walk_.route(); }
    std::optional<kinetra::Vec2> goal() const { return walk_.goal(); }
    bool walking() const { return walk_.following(); }

    bool walk_to(kinetra::Vec2 from, kinetra::Vec2 destination, const kinetra::Navigation &navigation);
    bool walk_to(kinetra::Vec2 from, kinetra::Vec2 destination, const RoutePlanning &planning);
    void stop() { walk_.stop(); }
    void invalidate() { walk_.invalidate(); }
    void translate(kinetra::Vec2 offset) { walk_.translate(offset); }
    void yield_to(const PlayerControl &control);
    kinetra::Vec2 advance(kinetra::Vec2 position, float dt, const kinetra::Navigation &navigation);
    kinetra::Vec2 advance(kinetra::Vec2 position, float dt, const RoutePlanning &planning);
    void arrive(kinetra::Vec2 position) { walk_.arrive(position); }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    float length_scale_;
    kinetra::RouteFollower walk_;
};
}
