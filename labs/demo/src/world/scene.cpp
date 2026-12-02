#include "demo/world/scene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/random.h>
#include <random>
#include <stdexcept>
#include <utility>

namespace demo {
using namespace kinetra;
Scene::Scene(int count, std::uint32_t seed, Scenario scenario) : scenario_(scenario), streamer_(seed) {
    if (count < 0 || count > 300)
        throw std::invalid_argument("Initial agent count must be 0..300");
    if (scenario_ != Scenario::terrain) {
        arrange_scenario(seed);
        return;
    }
    populate_initial(count, seed);
    add_player_and_props();
    // No terrain yet: the first stream() loads it.
    bodies_.load_terrain({});
    // Initial agents already populate these chunks; exploration adds agents elsewhere.
    for (int y = -2; count > 0 && y <= 0; ++y)
        for (int x = -2; x <= 1; ++x)
            populated_.emplace(x, y);
}

void Scene::populate_initial(int count, std::uint32_t seed) {
    // Use the world seed for dispersed, repeatable spawn candidates. Temporary
    // terrain covers the spawn area so agents cannot start inside obstacles.
    Terrain spawn_terrain(seed);
    spawn_terrain.update({{-96, -96}, {96, 96}});
    std::mt19937 random(seed);
    for (int i = 0; i < count; ++i) {
        bool placed = false;
        for (int attempt = 0; attempt < 1000 && !placed; ++attempt) {
            const Vec2 position{uniform_between(random, -36, 36), uniform_between(random, -42, 6)};
            placed = spawn(position, spawn_terrain.chunks());
        }
        if (!placed)
            throw std::runtime_error("Could not place initial population safely");
    }
}

void Scene::add_player_and_props() {
    Body b;
    b.motion = Motion::controlled;
    b.shape = Shape::box;
    b.position = {0, -18};
    b.half_extents = {0.65f, 0.4f};
    b.friction = 0;
    bodies_.set_player(bodies_.add(b));
    for (int i = 0; i < 6; ++i) {
        Body ball;
        if (i >= 2)
            ball = regular_polygon(i == 2 ? 3 : i == 3 ? 5 : 6, 0.5f);
        else
            ball.shape = i % 2 ? Shape::circle : Shape::box;
        ball.position = {-22.f + float(i) * 8, 16};
        ball.velocity = {i % 2 ? -4.f : 4.f, -1};
        ball.angle = 0.35f * float(i);
        ball.angular_velocity = 0.7f;
        ball.restitution = 0.9f;
        bodies_.add(ball);
    }
}

void Scene::arrange(std::vector<Body> movers, std::size_t player, std::vector<Body> obstacles,
                    Aabb navigation_area) {
    if (player >= movers.size())
        throw std::invalid_argument("Arranged player must be one of the movers");
    for (const auto &agent : agents_)
        if (agent.body_id() >= movers.size() || agent.body_id() == player)
            throw std::invalid_argument("Every agent needs an arranged mover other than the player");
    // The streamer validates the area before it changes anything, so a rejected area leaves
    // the scene as it was.
    streamer_.arrange(std::move(obstacles), navigation_area);
    passing_adapter().end(agents_);
    bodies_.arrange(movers, player, streamer_.loaded());
    walker_.stop();
    for (auto &agent : agents_)
        agent.invalidate_route();
}

void Scene::stream(const Camera2D &camera) {
    camera.validate();
    const Vec2 half_view = camera.viewport / (2 * camera.pixels_per_unit);
    view_ = {camera.position - half_view, camera.position + half_view};
    if (scenario_ != Scenario::terrain)
        return;
    if (!following_)
        streamer_.sample_preview(view_);
    // Lifecycle distances are player-centered and independent of Ghost and current zoom.
    const auto center = bodies_.body(bodies_.player()).position;
    const Vec2 active_half = camera.viewport * (1.75f / (2 * 17.f));
    const Aabb active_view{center - active_half, center + active_half};
    const Vec2 retained_half = camera.viewport * (1.25f / (2 * 5.f));
    const Aabb retained{center - retained_half, center + retained_half};
    const bool removed = evict_distant(retained);
    // Remember only resident chunks, allowing bounded state and fresh populations on return.
    std::erase_if(populated_, [&](const auto &coordinate) {
        const Vec2 corner{float(coordinate.first) * 32.f, float(coordinate.second) * 32.f};
        return !retained.overlaps({corner, corner + Vec2{32, 32}});
    });
    const bool changed = streamer_.update(retained) || removed;
    const auto moving = bodies_.movers();
    const std::vector<Body> movers(moving.begin(), moving.end());
    if (changed)
        keep_only(movers);
    const bool added = populate_chunks(active_view, movers, changed);
    if (changed || added)
        load_terrain(retained, active_view);
    for (auto &agent : agents_)
        agent.update_visibility(active_view, bodies_.body(agent.body_id()));
}

bool Scene::evict_distant(Aabb retained) {
    bool removed = false;
    std::vector<bool> discard(bodies_.moving_count());
    for (std::size_t id = 0; id < bodies_.moving_count(); ++id)
        if (id != bodies_.player() && !retained.overlaps(bounds(bodies_.body(id)))) {
            discard[id] = true;
            removed = true;
        }
    if (!removed)
        return false;
    passing_adapter().end(agents_);
    const auto remap = bodies_.remove(discard);
    // The recorded forces and aids belong to the old body ids.
    record_.forget();
    std::erase_if(agents_, [&](const Agent &a) {
        if (!discard[a.body_id()])
            return false;
        if (selection_.holds(a))
            selection_.clear();
        return true;
    });
    for (auto &agent : agents_)
        agent.remap_body(remap[agent.body_id()]);
    return true;
}

void Scene::keep_only(std::span<const Body> movers) {
    // The recorded forces and aids belong to the old body ids.
    record_.forget();
    bodies_.keep_only(movers);
}

bool Scene::populate_chunks(Aabb active_view, std::span<const Body> movers, bool terrain_dropped) {
    bool added = false;
    for (const auto &[coordinate, obstacles] : streamer_.terrain().chunks()) {
        const Vec2 corner{float(coordinate.first) * Terrain::chunk_size,
                          float(coordinate.second) * Terrain::chunk_size};
        if (!active_view.overlaps({corner, corner + Vec2{32, 32}}) || agents_.size() >= maximum_agents ||
            !populated_.insert(coordinate).second)
            continue;
        std::seed_seq sequence{streamer_.terrain().seed(), std::uint32_t(coordinate.first),
                               std::uint32_t(coordinate.second), 12345u};
        std::mt19937 random(sequence);
        // Remove disposable obstacles before inserting movers to retain stable indices.
        if (!terrain_dropped && !added)
            keep_only(movers);
        added = true;
        for (int attempt = 0, made = 0; attempt < 160 && made < 12 && agents_.size() < maximum_agents;
             ++attempt) {
            if (spawn(corner + Vec2{uniform_between(random, 2, 30), uniform_between(random, 2, 30)},
                      streamer_.terrain().chunks()))
                ++made;
        }
    }
    return added;
}

void Scene::load_terrain(Aabb retained, Aabb active_view) {
    streamer_.load(retained, active_view, bodies_);
    for (auto &agent : agents_)
        agent.invalidate_route();
    walker_.invalidate();
}

bool Scene::teleport(Vec2 destination) {
    if (!finite(destination) || !view_.overlaps({destination, destination}))
        return false;
    Body candidate = bodies_.body(bodies_.player());
    candidate.position = destination;
    if (scenario_ == Scenario::terrain) {
        if (streamer_.terrain().blocked(candidate))
            return false;
    } else {
        const auto extent = bounds(candidate);
        if (extent.min.x < scenario_area.min.x || extent.min.y < scenario_area.min.y ||
            extent.max.x > scenario_area.max.x || extent.max.y > scenario_area.max.y)
            return false;
    }
    for (std::size_t i = 0; i < bodies_.world().bodies().size(); ++i)
        if (i != bodies_.player() && collide(candidate, bodies_.body(i)))
            return false;
    candidate.velocity = candidate.acceleration = {};
    candidate.angular_velocity = 0;
    bodies_.body(bodies_.player()) = candidate;
    walker_.stop();
    return true;
}

bool Scene::walk_to(Vec2 destination) {
    return walker_.walk_to(bodies_.body(bodies_.player()).position, destination, streamer_.navigation());
}

bool Scene::select_or_target(Vec2 destination) {
    if (selection_.pick(agents_, bodies_, destination))
        return true;
    if (selection_.home()) {
        if (const auto index = selection_.index(agents_)) {
            command_agent(*index, destination);
            return true;
        }
        selection_.clear();
    }
    return false;
}

void Scene::target_agents(Vec2 destination) {
    for (std::size_t i = 0; i < agents_.size(); ++i)
        command_agent(i, destination);
}

void Scene::command_agent(std::size_t index, Vec2 destination) {
    auto &agent = agents_.at(index);
    if (agent.active())
        passing_adapter().cancel(agent.body_id(), agents_);
    agent.retarget(destination);
    // A dormant agent ignores the command, so the showcase keeps it.
    if (showcase_ && agent.active())
        showcase_->release(index);
}

void Scene::set_showcase(Showcase showcase) {
    if (scenario_ == Scenario::terrain)
        throw std::invalid_argument("Terrain's streaming changes its agents, so it cannot run a showcase");
    if (showcase.agent_count() != agents_.size())
        throw std::invalid_argument("A showcase needs exactly one entry per agent of the scene");
    showcase_ = std::move(showcase);
    for (auto &agent : agents_)
        agent.hold_on_arrival();
    // Start the first legs now, so the goals show before the first tick.
    advance_showcase(0);
}

void Scene::advance_showcase(float dt) {
    // A new goal ends the passing plan agreed for the old one, as a user's command does.
    for (const auto index : showcase_->update(dt, agents_))
        passing_adapter().cancel(agents_[index].body_id(), agents_);
}

void Scene::place_agents(std::span<const std::size_t> bodies, std::uint32_t seed) {
    std::vector<bool> taken(bodies_.moving_count());
    for (auto id : bodies) {
        if (id >= bodies_.moving_count() || id == bodies_.player() || taken[id])
            throw std::invalid_argument("Placed agents need distinct moving bodies other than the player");
        taken[id] = true;
    }
    passing_adapter().end(agents_);
    agents_.clear();
    showcase_.reset();
    selection_.clear();
    for (auto id : bodies) {
        const auto &body = bodies_.body(id);
        auto &agent = agents_.emplace_back(id, body.position, seed);
        agent.update_visibility(bounds(body), body);
    }
}

void Scene::set_passing(bool passing) {
    passing_adapter().set(passing, agents_);
}

void Scene::follow(Camera2D &camera) const {
    if (following_)
        camera.position = scenario_ == Scenario::terrain ? bodies_.body(bodies_.player()).position : Vec2{};
}

std::optional<std::size_t> Scene::selected_body() const {
    if (const auto index = selection_.index(agents_))
        return agents_[*index].body_id();
    return std::nullopt;
}

void Scene::update(float dt, const PlayerControl &control) {
    validate(tuning_);
    record_.begin_tick(bodies_.moving_count(),
                       record_.aided_bodies() == AidedBodies::selected ? selected_body() : std::nullopt);
    passing_adapter().clear_events();
    if (showcase_)
        advance_showcase(dt);
    TickContext context{.dt = dt,
                        .control = control,
                        .tuning = tuning_,
                        .reciprocal_avoidance = reciprocal_avoidance_,
                        .bodies = bodies_,
                        .terrain = streamer_,
                        .agents = agents_,
                        .walker = walker_,
                        .record = record_};
    tick_.run(context);
}

bool Scene::spawn(Vec2 position, const Terrain::Chunks &chunks) {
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
    for (const auto &other : bodies_.world().bodies())
        if (length(other.position - position) < 1.5f)
            return false;
    for (const auto &[coordinate, obstacles] : chunks)
        for (const auto &obstacle : obstacles)
            if (collide(b, obstacle))
                return false;
    agents_.emplace_back(bodies_.add(b), position, streamer_.terrain().seed());
    return true;
}
} // namespace demo
