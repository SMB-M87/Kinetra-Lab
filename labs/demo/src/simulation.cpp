#include "demo/simulation.h"

#include <cstddef>
#include <kinetra/simulation/math.h>
#include <stdexcept>
#include <utility>
#include <vector>

namespace demo {
using namespace kinetra;
Simulation::Simulation(int count, std::uint32_t seed, Scenario scenario)
    : scenario_(scenario), streamer_(seed) {
    if (count < 0 || count > 300)
        throw std::invalid_argument("Initial agent count must be 0..300");
    if (scenario_ != Scenario::terrain) {
        arrange_scenario(seed);
        return;
    }
    population_.populate_initial(count, seed, bodies_);
    add_player_and_props();
    // No terrain yet: the first stream() loads it.
    bodies_.load_terrain({});
}

void Simulation::add_player_and_props() {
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

void Simulation::arrange(std::vector<Body> movers, std::size_t player, std::vector<Body> obstacles,
                         Aabb navigation_area) {
    if (player >= movers.size())
        throw std::invalid_argument("Arranged player must be one of the movers");
    for (const auto &agent : population_.agents())
        if (agent.body_id() >= movers.size() || agent.body_id() == player)
            throw std::invalid_argument("Every agent needs an arranged mover other than the player");
    // The streamer validates the area before it changes anything, so a rejected area leaves
    // the simulation as it was.
    streamer_.arrange(std::move(obstacles), navigation_area);
    passing_adapter().end(population_.agents());
    bodies_.arrange(movers, player, streamer_.loaded());
    walker_.stop();
    population_.invalidate_routes();
}

void Simulation::stream(const Camera2D &camera) {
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
    population_.forget_chunks(retained);
    const bool changed = streamer_.update(retained) || removed;
    if (changed) {
        const auto moving = bodies_.movers();
        const std::vector<Body> movers(moving.begin(), moving.end());
        bodies_.keep_only(movers);
    }
    const bool added = population_.populate_chunks(active_view, streamer_.terrain(), bodies_, changed);
    if (changed || added) {
        // The recorded forces and aids belong to the old body ids.
        record_.forget();
        load_terrain(retained, active_view);
    }
    population_.wake(active_view, bodies_);
}

bool Simulation::evict_distant(Aabb retained) {
    bool removed = false;
    std::vector<bool> discard(bodies_.moving_count());
    for (std::size_t id = 0; id < bodies_.moving_count(); ++id)
        if (id != bodies_.player() && !retained.overlaps(bounds(bodies_.body(id)))) {
            discard[id] = true;
            removed = true;
        }
    if (!removed)
        return false;
    passing_adapter().end(population_.agents());
    const auto remap = bodies_.remove(discard);
    // The recorded forces and aids belong to the old body ids.
    record_.forget();
    population_.evict(discard, remap, selection_);
    return true;
}

void Simulation::load_terrain(Aabb retained, Aabb active_view) {
    streamer_.load(retained, active_view, bodies_);
    population_.invalidate_routes();
    walker_.invalidate();
}

bool Simulation::teleport(Vec2 destination) {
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

bool Simulation::walk_to(Vec2 destination) {
    return walker_.walk_to(bodies_.body(bodies_.player()).position, destination, streamer_.navigation());
}

bool Simulation::select_or_target(Vec2 destination) {
    if (selection_.pick(population_.agents(), bodies_, destination))
        return true;
    if (selection_.home()) {
        if (const auto index = selection_.index(population_.agents())) {
            command_agent(*index, destination);
            return true;
        }
        selection_.clear();
    }
    return false;
}

void Simulation::target_agents(Vec2 destination) {
    population_.command_all(destination, passing_adapter(), showcase_runner());
}

void Simulation::command_agent(std::size_t index, Vec2 destination) {
    population_.command(index, destination, passing_adapter(), showcase_runner());
}

void Simulation::set_showcase(Showcase showcase) {
    if (scenario_ == Scenario::terrain)
        throw std::invalid_argument("Terrain's streaming changes its agents, so it cannot run a showcase");
    showcase_runner().start(std::move(showcase), population_.agents(), passing_adapter());
}

void Simulation::place_agents(std::span<const std::size_t> bodies, std::uint32_t seed) {
    population_.place(bodies, seed, bodies_, passing_adapter());
    showcase_runner().stop();
    selection_.clear();
}

void Simulation::set_passing(bool passing) {
    passing_adapter().set(passing, population_.agents());
}

void Simulation::follow(Camera2D &camera) const {
    if (following_)
        camera.position = scenario_ == Scenario::terrain ? bodies_.body(bodies_.player()).position : Vec2{};
}

std::optional<std::size_t> Simulation::selected_body() const {
    if (const auto index = selection_.index(population_.agents()))
        return population_.agents()[*index].body_id();
    return std::nullopt;
}

void Simulation::update(float dt, const PlayerControl &control) {
    validate(tuning_);
    record_.begin_tick(bodies_.moving_count(),
                       record_.aided_bodies() == AidedBodies::selected ? selected_body() : std::nullopt);
    TickContext context{.dt = dt,
                        .control = control,
                        .tuning = tuning_,
                        .reciprocal_avoidance = reciprocal_avoidance_,
                        .bodies = bodies_,
                        .terrain = streamer_,
                        .agents = population_.agents(),
                        .walker = walker_,
                        .record = record_,
                        .passing = passing_adapter()};
    tick_.run(context);
}
} // namespace demo
