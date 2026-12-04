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
            populated_.insert({x, y});
}

namespace {
/// `area`, relative to `origin`, in world coordinates; unchanged at the world's origin.
Aabb in_world(Aabb area, Vec2 origin) {
    if (origin == Vec2{})
        return area;
    return {area.min + origin, area.max + origin};
}
} // namespace

bool Population::populate_chunks(Aabb active_view, const Terrain &terrain, BodyStore &bodies, Vec2 origin) {
    bool added = false;
    active_view = in_world(active_view, origin);
    for (const auto &[coordinate, obstacles] : terrain.chunks()) {
        const Aabb area = terrain.area(coordinate);
        const Vec2 corner = area.min;
        if (!active_view.overlaps(area) || agents_.size() >= maximum_agents ||
            !populated_.insert(coordinate).second)
            continue;
        std::seed_seq sequence{terrain.seed(), std::uint32_t(coordinate.x), std::uint32_t(coordinate.y),
                               12345u};
        std::mt19937 random(sequence);
        added = true;
        for (int attempt = 0, made = 0; attempt < 160 && made < 12 && agents_.size() < maximum_agents;
             ++attempt) {
            if (spawn(corner + Vec2{uniform_between(random, 2, 30), uniform_between(random, 2, 30)},
                      terrain.chunks(), bodies, terrain.seed(), origin))
                ++made;
        }
    }
    return added;
}

void Population::forget_chunks(Aabb retained, Vec2 origin) {
    retained = in_world(retained, origin);
    // Remember only resident chunks, allowing bounded state and fresh populations on return.
    std::erase_if(populated_, [&](const auto &coordinate) {
        const Vec2 corner{float(coordinate.x) * 32.f, float(coordinate.y) * 32.f};
        return !retained.overlaps({corner, corner + Vec2{32, 32}});
    });
}

void Population::place(std::span<const BodyHandle> movers, std::uint32_t seed, const BodyStore &bodies,
                       PassingAdapter &passing) {
    std::vector<bool> taken(bodies.moving_count());
    for (const auto mover : movers) {
        if (!bodies.moves(mover) || mover == bodies.player() || taken[bodies.mover_index(mover)])
            throw std::invalid_argument("Placed agents need distinct moving bodies other than the player");
        taken[bodies.mover_index(mover)] = true;
    }
    passing.end(agents_);
    agents_.clear();
    for (const auto mover : movers) {
        const auto &body = bodies.body(mover);
        auto &agent =
            agents_.emplace_back(mover, bodies.mover_index(mover), body.position, seed, length_scale_);
        agent.update_visibility(bounds(body), body);
    }
}

void Population::evict(const BodyStore &bodies, Selection &selection) {
    std::erase_if(agents_, [&](const Agent &a) {
        if (bodies.world().contains(a.body()))
            return false;
        if (selection.holds(a))
            selection.clear();
        return true;
    });
}

void Population::rebind(std::span<const std::size_t> movers, const BodyStore &bodies) {
    for (std::size_t i = 0; i < agents_.size(); ++i)
        agents_[i].rebind(bodies.movers()[movers[i]]);
}

void Population::command(std::size_t index, Vec2 destination, PassingAdapter &passing,
                         ShowcaseRunner &showcase) {
    auto &agent = agents_.at(index);
    if (agent.active())
        passing.cancel(agent.body(), agents_);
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
        agent.update_visibility(area, bodies.body(agent.body()));
}

void Population::invalidate_routes() {
    for (auto &agent : agents_)
        agent.invalidate_route();
}

bool Population::spawn(Vec2 position, const Terrain::Chunks &chunks, BodyStore &bodies, std::uint32_t seed,
                       Vec2 origin) {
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
    // The world point in the simulation's coordinates: where the body and its home lie.
    const Vec2 placed = origin == Vec2{} ? position : position - origin;
    // Movers keep their distance; terrain only must not overlap the new body (below).
    for (const auto mover : bodies.movers())
        if (length(bodies.body(mover).position - placed) < 1.5f)
            return false;
    for (const auto &[coordinate, obstacles] : chunks)
        for (const auto &obstacle : obstacles)
            if (collide(b, obstacle))
                return false;
    b.position = placed;
    const std::size_t mover = bodies.moving_count();
    agents_.emplace_back(bodies.add_mover(b), mover, placed, seed, length_scale_);
    return true;
}
} // namespace demo
