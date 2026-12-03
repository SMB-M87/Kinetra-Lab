#include "demo/world/player_walker.h"

#include "demo/world/route.h"

#include <kinetra/simulation/math.h>

namespace demo {
using namespace kinetra;

bool PlayerWalker::walk_to(Vec2 from, Vec2 destination, const Navigation &navigation) {
    // RouteFollower throws for a point that is not finite; a click there plans no walk.
    if (!finite(destination)) {
        walk_.stop();
        return false;
    }
    return walk_.follow(from, destination, route_planner(navigation));
}

void PlayerWalker::yield_to(const PlayerControl &control) {
    if (length(control.direction) > 0 || control.turn_left || control.turn_right)
        walk_.stop();
}

Vec2 PlayerWalker::advance(Vec2 position, float dt, const Navigation &navigation) {
    return walk_.advance(position, dt, route_planner(navigation),
                         visible_route_target(navigation, length_scale_));
}
} // namespace demo
