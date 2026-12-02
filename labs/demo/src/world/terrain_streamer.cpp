#include "demo/world/terrain_streamer.h"

#include <utility>

namespace demo {
using namespace kinetra;

void TerrainStreamer::load(Aabb retained, Aabb active_view, BodyStore &bodies) {
    loaded_.clear();
    std::vector<Aabb> terrain_bounds;
    for (const auto &[coordinate, chunk] : terrain_.chunks())
        for (const auto &body : chunk) {
            if (!retained.overlaps(bounds(body)))
                continue;
            loaded_.push_back(body);
            terrain_bounds.push_back(bounds(body));
        }
    bodies.load_terrain(loaded_);
    // Terrain changes only here, so its index is rebuilt here and not every tick.
    index_.rebuild(terrain_bounds);
    // Plan only around simulated actors, rather than allocating navigation
    // for the much larger debug residency area. Margin covers wander goals.
    const Vec2 route_margin{24, 24};
    navigation_.rebuild(active_view.expanded(route_margin), loaded_);
}

void TerrainStreamer::arrange(std::vector<Body> obstacles, Aabb navigation_area) {
    // Navigation validates before it replaces its snapshot, so a rejected area leaves the
    // streamer as it was.
    navigation_.rebuild(navigation_area, obstacles);
    std::vector<Aabb> obstacle_bounds;
    for (const auto &body : obstacles)
        obstacle_bounds.push_back(bounds(body));
    index_.rebuild(obstacle_bounds);
    loaded_ = std::move(obstacles);
}
} // namespace demo
