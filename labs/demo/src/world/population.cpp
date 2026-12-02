#include "demo/world/population.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>

#include <cmath>
#include <random>
#include <stdexcept>

namespace demo {
using namespace kinetra;

void Population::populate_initial(int count, std::uint32_t seed, BodyStore &bodies) {
    // Use the world seed for dispersed, repeatable spawn candidates. Temporary
    // terrain covers the spawn area so agents cannot start inside obstacles.
    Terrain spawn_terrain(seed);
    spawn_terrain.update({{-96, -96}, {96, 96}});
    std::mt19937 random(seed);
    for (int i = 0; i < count; ++i) {
        bool placed = false;
        for (int attempt = 0; attempt < 1000 && !placed; ++attempt) {
            const Vec2 position{uniform_between(random, -36, 36), uniform_between(random, -42, 6)};
            placed = spawn(position, spawn_terrain.chunks(), bodies, spawn_terrain.seed());
        }
        if (!placed)
            throw std::runtime_error("Could not place initial population safely");
    }
    // Initial agents already populate these chunks; exploration adds agents elsewhere.
    for (int y = -2; count > 0 && y <= 0; ++y)
        for (int x = -2; x <= 1; ++x)
            populated_.emplace(x, y);
}

bool Population::populate_chunks(Aabb active_view, const Terrain &terrain, BodyStore &bodies,
                                 bool terrain_dropped) {
    bool added = false;
    for (const auto &[coordinate, obstacles] : terrain.chunks()) {
        const Vec2 corner{float(coordinate.first) * Terrain::chunk_size,
                          float(coordinate.second) * Terrain::chunk_size};
        if (!active_view.overlaps({corner, corner + Vec2{32, 32}}) || agents_.size() >= maximum_agents ||
            !populated_.insert(coordinate).second)
            continue;
        std::seed_seq sequence{terrain.seed(), std::uint32_t(coordinate.first),
                               std::uint32_t(coordinate.second), 12345u};
        std::mt19937 random(sequence);
        // Remove disposable obstacles before inserting movers to retain stable indices.
        if (!terrain_dropped && !added) {
            const auto moving = bodies.movers();
            const std::vector<Body> movers(moving.begin(), moving.end());
            bodies.keep_only(movers);
        }
        added = true;
        for (int attempt = 0, made = 0; attempt < 160 && made < 12 && agents_.size() < maximum_agents;
             ++attempt) {
            if (spawn(corner + Vec2{uniform_between(random, 2, 30), uniform_between(random, 2, 30)},
                      terrain.chunks(), bodies, terrain.seed()))
                ++made;
        }
    }
    return added;
}

void Population::forget_chunks(Aabb retained) {
    // Remember only resident chunks, allowing bounded state and fresh populations on return.
    std::erase_if(populated_, [&](const auto &coordinate) {
        const Vec2 corner{float(coordinate.first) * 32.f, float(coordinate.second) * 32.f};
        return !retained.overlaps({corner, corner + Vec2{32, 32}});
    });
}

void Population::place(std::span<const std::size_t> ids, std::uint32_t seed, const BodyStore &bodies,
                       PassingAdapter &passing) {
    std::vector<bool> taken(bodies.moving_count());
    for (auto id : ids) {
        if (id >= bodies.moving_count() || id == bodies.player() || taken[id])
            throw std::invalid_argument("Placed agents need distinct moving bodies other than the player");
        taken[id] = true;
    }
    passing.end(agents_);
    agents_.clear();
    for (auto id : ids) {
        const auto &body = bodies.body(id);
        auto &agent = agents_.emplace_back(id, body.position, seed);
        agent.update_visibility(bounds(body), body);
    }
}

void Population::evict(const std::vector<bool> &discard, std::span<const std::size_t> remap,
                       Selection &selection) {
    std::erase_if(agents_, [&](const Agent &a) {
        if (!discard[a.body_id()])
            return false;
        if (selection.holds(a))
            selection.clear();
        return true;
    });
    for (auto &agent : agents_)
        agent.remap_body(remap[agent.body_id()]);
}

void Population::command(std::size_t index, Vec2 destination, PassingAdapter &passing,
                         ShowcaseRunner &showcase) {
    auto &agent = agents_.at(index);
    if (agent.active())
        passing.cancel(agent.body_id(), agents_);
    agent.retarget(destination);
    // A dormant agent ignores the command, so the showcase keeps it.
    if (agent.active())
        showcase.release(index);
}

void Population::command_all(Vec2 destination, PassingAdapter &passing, ShowcaseRunner &showcase) {
    for (std::size_t i = 0; i < agents_.size(); ++i)
        command(i, destination, passing, showcase);
}

void Population::wake(Aabb area, const BodyStore &bodies) {
    for (auto &agent : agents_)
        agent.update_visibility(area, bodies.body(agent.body_id()));
}

void Population::invalidate_routes() {
    for (auto &agent : agents_)
        agent.invalidate_route();
}

bool Population::spawn(Vec2 position, const Terrain::Chunks &chunks, BodyStore &bodies, std::uint32_t seed) {
    if (distance(position, {0, -18}) < 3 ||
        (position.x > -24 && position.x < 20 && std::abs(position.y - 16) < 2))
        return false;
    Body b;
    const auto variant = agents_.size() % 5;
    if (variant >= 2)
        b = regular_polygon(variant == 2 ? 3 : variant == 3 ? 5 : 6, 0.32f);
    b.position = position;
    b.motion = Motion::controlled;
    if (variant < 2)
        b.shape = variant == 0 ? Shape::box : Shape::circle;
    b.motion = agents_.size() % 4 == 0 ? Motion::dynamic : Motion::controlled;
    b.half_extents = {0.4f, 0.25f};
    b.radius = 0.32f;
    b.friction = 0;
    for (const auto &other : bodies.world().bodies())
        if (length(other.position - position) < 1.5f)
            return false;
    for (const auto &[coordinate, obstacles] : chunks)
        for (const auto &obstacle : obstacles)
            if (collide(b, obstacle))
                return false;
    agents_.emplace_back(bodies.add(b), position, seed);
    return true;
}
} // namespace demo
