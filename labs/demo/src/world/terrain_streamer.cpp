#include "demo/world/terrain_streamer.h"

#include <utility>

namespace demo {
using namespace kinetra;

Body TerrainStreamer::local(Body body) const {
    // At the world's origin nothing is subtracted, so that the terrain keeps its bits.
    if (origin_ != Terrain::Coordinate{})
        body.position -= origin();
    return body;
}

bool TerrainStreamer::blocked(const Body &body) const {
    if (origin_ == Terrain::Coordinate{})
        return terrain_.blocked(body);
    Body placed = body;
    placed.position += origin();
    return terrain_.blocked(placed);
}

Aabb TerrainStreamer::world(Aabb area) const {
    if (origin_ == Terrain::Coordinate{})
        return area;
    // Only selects chunks: its rounding far out moves a chunk boundary by a float step.
    const Vec2 corner = origin();
    return {area.min + corner, area.max + corner};
}

void TerrainStreamer::index_loaded() {
    std::vector<Aabb> terrain_bounds;
    terrain_bounds.reserve(loaded_.size());
    for (const auto &body : loaded_)
        terrain_bounds.push_back(bounds(body));
    index_.rebuild(terrain_bounds);
}

void TerrainStreamer::rebase(Terrain::Coordinate origin, BodyStore &bodies) {
    const Vec2 offset = this->origin() - terrain_.area(origin).min;
    origin_ = origin;
    for (std::size_t i = 0; i < loaded_.size(); ++i) {
        auto &body = loaded_[i];
        // A chunk's body becomes local() of the chunk again, so that it is the body a load in
        // the new frame gives and keeps its handle there; an arranged obstacle just moves.
        const auto chunk = sources_[i] ? terrain_.chunks().find(sources_[i]->first) : terrain_.chunks().end();
        if (chunk != terrain_.chunks().end())
            body.position = local(chunk->second[sources_[i]->second]).position;
        else
            body.position += offset;
        if (handles_[i] != BodyHandle{} && bodies.world().contains(handles_[i]))
            bodies.body(handles_[i]).position = body.position;
    }
    index_loaded();
}

void TerrainStreamer::load(Aabb retained, Aabb active_view, BodyStore &bodies) {
    std::vector<Body> loaded;
    std::vector<std::optional<Source>> sources;
    std::vector<BodyHandle> handles;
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
            Body body = local(chunk[i]);
            if (!retained.overlaps(bounds(body)))
                continue;
            const Source source{coordinate, i};
            drop_old_before(source);
            const bool kept = old < sources_.size() && sources_[old] == source;
            handles.push_back(kept ? handles_[old] : BodyHandle{});
            old += kept;
            loaded.push_back(std::move(body));
            sources.emplace_back(source);
        }
    // Every old body after the last new one is no longer loaded.
    for (; old < sources_.size(); ++old)
        if (handles_[old] != BodyHandle{})
            dropped_.push_back(handles_[old]);
    loaded_ = std::move(loaded);
    sources_ = std::move(sources);
    handles_ = std::move(handles);
    place(bodies);
    // Terrain changes only here and in rebase(), so its index is rebuilt there and not every
    // tick.
    index_loaded();
    // Plan only around simulated actors, rather than allocating navigation
    // for the much larger debug residency area. Margin covers wander goals.
    const Vec2 route_margin{24, 24};
    navigation_.rebuild(active_view.expanded(route_margin), loaded_);
    navigation_area_ = active_view.expanded(route_margin);
    ++navigation_revision_;
}

void TerrainStreamer::arrange(std::vector<Body> obstacles, Aabb navigation_area) {
    // Navigation validates before it replaces its snapshot, so a rejected area leaves the
    // streamer as it was.
    navigation_.rebuild(navigation_area, obstacles);
    navigation_area_ = navigation_area;
    ++navigation_revision_;
    for (const auto handle : handles_)
        if (handle != BodyHandle{})
            dropped_.push_back(handle);
    loaded_ = std::move(obstacles);
    sources_.assign(loaded_.size(), std::nullopt);
    handles_.assign(loaded_.size(), BodyHandle{});
    index_loaded();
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
