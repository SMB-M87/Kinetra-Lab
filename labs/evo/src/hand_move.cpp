#include "evo/world.h"

#include <algorithm>

namespace evo {

bool World::within_world(kinetra::Vec2 point, float radius) const {
    if (!kinetra::finite(point))
        return false;
    constexpr float limit = OpenTerrain::coordinate_limit - OpenTerrain::tile_size;
    const auto land = open_ ? kinetra::Aabb{{-limit, -limit}, {limit, limit}} : bounds_;
    return land.expanded({-radius, -radius}).overlaps({point, point});
}

World::Standing World::standing(kinetra::Vec2 point, float radius) const {
    if (!within_world(point, radius))
        return Standing::outside;
    if (!off_rocks(point, radius, true))
        return Standing::blocked;
    return flooded(point, radius) ? Standing::flooded : Standing::free;
}

World::Standing World::standing_for(const Creature &creature, kinetra::Vec2 point) const {
    const float radius = radius_of(creature);
    const auto alone = standing(point, radius);
    if (alone != Standing::free || !settings_.bodies)
        return alone;
    const bool taken = std::ranges::any_of(creatures_, [&](const Creature &other) {
        return other.id != creature.id &&
               kinetra::distance(other.position, point) < radius + radius_of(other);
    });
    return taken ? Standing::taken : Standing::free;
}

bool World::move_creature(std::uint32_t id, kinetra::Vec2 point) {
    const auto found = std::ranges::find(creatures_, id, &Creature::id);
    if (found == creatures_.end() || standing_for(*found, point) != Standing::free)
        return false;
    auto &creature = *found;
    const float radius = radius_of(creature);
    explore(kinetra::Aabb{point, point}.expanded({radius, radius}));
    creature.position = point;
    creature.velocity = {};
    creature.angular_velocity = 0;
    creature.action = {};
    creature.exploring = false;
    creature.heard_from.reset();
    creature.wears_road = false;
    creature.on_road = roads_ && roads_->carries(point);
    if (river_ && settings_.settling && creature.role == Role::grazer)
        begin_trip_knowing_ford(creature);
    ++tally_.moved;
    return true;
}

}
