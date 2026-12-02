#include "demo/world/terrain_streamer.h"

#include <utility>

namespace demo {
using namespace kinetra;

void TerrainStreamer::load(Aabb retained, Aabb active_view, BodyStore &bodies) {
    std::vector<Body> loaded;
    std::vector<std::optional<Source>> sources;
    std::vector<BodyHandle> handles;
    std::vector<Aabb> terrain_bounds;
    // Both the old and the new sources are in chunk order (an arranged obstacle has none), so
    // one pass over the new ones finds each old body that stays loaded, and keeps its handle.
    std::size_t old = 0;
    const auto drop_old_before = [&](const Source &source) {
        while (old < sources_.size() && (!sources_[old] || *sources_[old] < source)) {
            if (handles_[old] != BodyHandle{})
                dropped_.push_back(handles_[old]);
            ++old;
        }
    };
    for (const auto &[coordinate, chunk] : terrain_.chunks())
        for (std::size_t i = 0; i < chunk.size(); ++i) {
            const auto &body = chunk[i];
            if (!retained.overlaps(bounds(body)))
                continue;
            const Source source{coordinate, i};
            drop_old_before(source);
            const bool kept = old < sources_.size() && sources_[old] == source;
            handles.push_back(kept ? handles_[old] : BodyHandle{});
            old += kept;
            loaded.push_back(body);
            sources.emplace_back(source);
            terrain_bounds.push_back(bounds(body));
        }
    // Every old body after the last new one is no longer loaded.
    for (; old < sources_.size(); ++old)
        if (handles_[old] != BodyHandle{})
            dropped_.push_back(handles_[old]);
    loaded_ = std::move(loaded);
    sources_ = std::move(sources);
    handles_ = std::move(handles);
    place(bodies);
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
    for (const auto handle : handles_)
        if (handle != BodyHandle{})
            dropped_.push_back(handle);
    loaded_ = std::move(obstacles);
    sources_.assign(loaded_.size(), std::nullopt);
    handles_.assign(loaded_.size(), BodyHandle{});
}

void TerrainStreamer::place(BodyStore &bodies) {
    for (const auto handle : dropped_)
        if (bodies.world().contains(handle))
            bodies.remove_terrain(handle);
    dropped_.clear();
    for (std::size_t i = 0; i < loaded_.size(); ++i)
        if (handles_[i] == BodyHandle{})
            handles_[i] = bodies.insert_terrain(loaded_[i]);
}
} // namespace demo
