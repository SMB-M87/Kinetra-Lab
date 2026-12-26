#include "demo/world/terrain_streamer.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace demo {
using namespace kinetra;

Body TerrainStreamer::local(Body body) const {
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
    const Vec2 corner = origin();
    return {area.min + corner, area.max + corner};
}

bool TerrainStreamer::loads(Terrain::Coordinate chunk, std::size_t body) const {
    return std::ranges::binary_search(sources_, std::optional(Source{chunk, body}));
}

std::vector<Body> TerrainStreamer::unloaded(Aabb area) const {
    std::vector<Body> found;
    for (const auto &[coordinate, bodies] : preview_.chunks())
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            if (loads(coordinate, i))
                continue;
            Body body = local(bodies[i]);
            if (area.overlaps(bounds(body)))
                found.push_back(std::move(body));
        }
    return found;
}

bool TerrainStreamer::way_clear(float radius, Vec2 from, Vec2 to, const ContactSettings &contact) const {
    return way_clear(radius, radius, from, to, contact);
}

bool TerrainStreamer::way_clear(float radius, float core, Vec2 from, Vec2 to,
                                const ContactSettings &contact) const {
    Body sweep;
    sweep.shape = Shape::circle;
    sweep.position = from;
    sweep.radius = radius;
    for (const auto index : loaded_near(swept_box_bounds(from, to, {radius, radius}))) {
        const auto hit = sweep_circle(sweep, to, loaded_[index], contact);
        if (!hit)
            continue;
        const float beside = radius - hit->contact.penetration;
        if (hit->fraction > 0 || beside <= core)
            return false;
        Body narrowed = sweep;
        narrowed.radius = beside - contact.penetration_slop;
        if (sweep_circle(narrowed, to, loaded_[index], contact))
            return false;
    }
    return true;
}

BodySweep TerrainStreamer::body_clear(const Body &body, const ContactSettings &contact) const {
    return {this, &contact, bounding_radius(body) - contact.penetration_slop,
            inner_radius(body) - contact.penetration_slop};
}

bool BodySweep::operator()(Vec2 from, Vec2 to) const {
    return terrain->way_clear(radius, core, from, to, *contact);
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
    for (; old < sources_.size(); ++old)
        if (handles_[old] != BodyHandle{})
            dropped_.push_back(handles_[old]);
    loaded_ = std::move(loaded);
    sources_ = std::move(sources);
    handles_ = std::move(handles);
    place(bodies);
    index_loaded();
    const Vec2 route_margin{24, 24};
    navigation_.rebuild(active_view.expanded(route_margin), loaded_);
    navigation_area_ = active_view.expanded(route_margin);
    ++navigation_revision_;
}

void TerrainStreamer::arrange(std::vector<Body> obstacles, Aabb navigation_area) {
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

void TerrainStreamer::insert(std::size_t index, const Body &body, BodyStore &bodies) {
    const auto at = std::ptrdiff_t(index);
    loaded_.insert(loaded_.begin() + at, body);
    sources_.insert(sources_.begin() + at, std::nullopt);
    handles_.insert(handles_.begin() + at, bodies.insert_terrain(body));
}

void TerrainStreamer::remove(std::size_t index, BodyStore &bodies) {
    const auto at = std::ptrdiff_t(index);
    bodies.remove_terrain(handles_[index]);
    loaded_.erase(loaded_.begin() + at);
    sources_.erase(sources_.begin() + at);
    handles_.erase(handles_.begin() + at);
}

void TerrainStreamer::rebuild_navigation() {
    index_loaded();
    navigation_.rebuild(navigation_area_, loaded_);
    ++navigation_revision_;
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
}
