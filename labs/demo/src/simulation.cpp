#include "demo/simulation.h"

#include <cmath>
#include <cstddef>
#include <kinetra/simulation/math.h>
#include <stdexcept>
#include <utility>
#include <vector>

namespace demo {
using namespace kinetra;
namespace {
void require_length_scale(float length_scale) {
    if (!std::isfinite(length_scale) || !(length_scale > 0))
        throw std::invalid_argument("The length scale must be finite and positive");
}
}

Simulation::Simulation(int count, std::uint32_t seed, Scenario scenario, float length_scale)
    : length_scale_(length_scale), bodies_(length_scale), scenario_(scenario),
      name_(scenario_label(scenario)), streamer_(seed, length_scale), walker_(length_scale),
      population_(length_scale) {
    require_length_scale(length_scale);
    if (count < 0 || count > 300)
        throw std::invalid_argument("Initial agent count must be 0..300");
    if (scenario != Scenario::terrain) {
        arrange_layout(builtin_layout(scenario), seed);
        return;
    }
    population_.populate_initial(count, seed, bodies_);
    add_player_and_props();
}

Simulation::Simulation(const SceneLayout &layout, std::uint32_t seed, std::string name, float length_scale)
    : length_scale_(length_scale), bodies_(length_scale), name_(std::move(name)),
      streamer_(seed, length_scale), walker_(length_scale), population_(length_scale) {
    require_length_scale(length_scale);
    arrange_layout(layout, seed);
}

void Simulation::add_player_and_props() {
    Body b;
    b.motion = Motion::controlled;
    b.shape = Shape::box;
    b.position = {0, -18};
    b.half_extents = {0.65f, 0.4f};
    b.friction = 0;
    bodies_.set_player(bodies_.add_mover(b));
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
        bodies_.add_mover(ball);
    }
}

void Simulation::arrange(std::vector<Body> movers, std::size_t player, std::vector<Body> obstacles,
                         Aabb navigation_area) {
    if (player >= movers.size())
        throw std::invalid_argument("Arranged player must be one of the movers");
    std::vector<std::size_t> agent_movers;
    for (const auto &agent : population_.agents()) {
        const auto mover = bodies_.mover_index(agent.body());
        if (mover >= movers.size() || mover == player)
            throw std::invalid_argument("Every agent needs an arranged mover other than the player");
        agent_movers.push_back(mover);
    }
    const auto center = navigation_area.center();
    const Terrain::Coordinate arranged =
        finite(center) ? streamer_.terrain().chunk_of(center) : Terrain::Coordinate{};
    const Vec2 corner = streamer_.terrain().area(arranged).min;
    if (arranged != Terrain::Coordinate{}) {
        for (auto &body : movers)
            body.position -= corner;
        for (auto &body : obstacles)
            body.position -= corner;
        navigation_area = {navigation_area.min - corner, navigation_area.max - corner};
    }
    streamer_.arrange(std::move(obstacles), navigation_area);
    if (arranged != streamer_.origin_chunk()) {
        translate_kept(origin() - corner);
        showcase_runner().stop();
        streamer_.set_origin(arranged);
    }
    passing_adapter().end(population_.agents());
    bodies_.arrange(movers, player);
    streamer_.place(bodies_);
    population_.rebind(agent_movers, bodies_);
    walker_.stop();
    population_.invalidate_routes();
    record_.forget();
    steering_inputs_ = {};
}

std::vector<Body> Simulation::unloaded_terrain() const {
    return scenario_ == Scenario::terrain ? streamer_.unloaded(view_) : std::vector<Body>{};
}

void Simulation::see(Aabb visible_floor) {
    view_ = visible_floor;
    if (scenario_ == Scenario::terrain)
        streamer_.sample_preview(view_);
}

void Simulation::stream(const Camera2D &camera, std::optional<Aabb> visible_floor) {
    camera.validate();
    const Vec2 half_view = camera.viewport / (2 * camera.pixels_per_unit);
    view_ = visible_floor.value_or(Aabb{camera.position - half_view, camera.position + half_view});
    if (scenario_ != Scenario::terrain)
        return;
    bool rebased = false;
    const auto player = bodies_.body(bodies_.player()).position;
    const float limit = float(rebase_chunks) * Terrain::chunk_size;
    if (std::abs(player.x) > limit || std::abs(player.y) > limit) {
        const auto chunk = streamer_.terrain().chunk_of(player);
        const auto from = streamer_.origin_chunk();
        rebase({from.x + chunk.x, from.y + chunk.y});
        rebased = true;
    }
    if (!following_ || visible_floor)
        streamer_.sample_preview(view_);
    const auto center = bodies_.body(bodies_.player()).position;
    const Vec2 active_half = camera.viewport * (1.75f / (2 * 17.f));
    const Aabb active_view{center - active_half, center + active_half};
    const Vec2 retained_half = camera.viewport * (1.25f / (2 * 5.f));
    const Aabb retained{center - retained_half, center + retained_half};
    const bool removed = evict_distant(retained);
    population_.forget_chunks(retained, origin());
    const bool changed = streamer_.update(retained) || removed || rebased;
    const bool added = population_.populate_chunks(active_view, streamer_.terrain(), bodies_, origin());
    if (changed || added) {
        record_.forget();
        steering_inputs_ = {};
        load_terrain(retained, active_view);
    }
    population_.wake(active_view, bodies_);
}

bool Simulation::evict_distant(Aabb retained) {
    std::vector<BodyHandle> evicted;
    for (const auto mover : bodies_.movers())
        if (mover != bodies_.player() && !retained.overlaps(bounds(bodies_.body(mover))))
            evicted.push_back(mover);
    if (evicted.empty())
        return false;
    passing_adapter().end(population_.agents());
    bodies_.evict(evicted);
    record_.forget();
    steering_inputs_ = {};
    population_.evict(bodies_, selection_);
    return true;
}

void Simulation::translate_kept(Vec2 offset) {
    const auto move = [&](Vec2 point) {
        if (offset.x != 0)
            point.x += offset.x;
        if (offset.y != 0)
            point.y += offset.y;
        return point;
    };
    population_.translate(offset);
    walker_.translate(offset);
    selection_.translate(offset);
    passing_adapter().translate(offset);
    view_ = {move(view_.min), move(view_.max)};
    record_.forget();
    steering_inputs_ = {};
}

void Simulation::rebase(Terrain::Coordinate origin) {
    const Vec2 offset = this->origin() - streamer_.terrain().area(origin).min;
    bodies_.translate_movers(offset);
    streamer_.rebase(origin, bodies_);
    translate_kept(offset);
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
        if (streamer_.blocked(candidate))
            return false;
    } else {
        const auto extent = bounds(candidate);
        if (extent.min.x < scenario_area.min.x || extent.min.y < scenario_area.min.y ||
            extent.max.x > scenario_area.max.x || extent.max.y > scenario_area.max.y)
            return false;
    }
    const auto &world = bodies_.world();
    for (std::size_t i = 0; i < world.bodies().size(); ++i)
        if (world.handle(i) != bodies_.player() && collide(candidate, world.body(i)))
            return false;
    candidate.velocity = candidate.acceleration = {};
    candidate.angular_velocity = 0;
    bodies_.body(bodies_.player()) = candidate;
    walker_.stop();
    return true;
}

bool Simulation::walk_to(Vec2 destination) {
    int fallbacks = 0, plans = 0;
    const bool walking =
        walker_.walk_to(bodies_.body(bodies_.player()).position, destination,
                        route_planning(streamer_.navigation(), streamer_.corridor_grid(), tuning_.paths,
                                       tuning_.motion, length_scale_, &fallbacks, &plans));
    smoothing_fallbacks_ += std::uint64_t(fallbacks);
    route_plans_ += std::uint64_t(plans);
    return walking;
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

bool Simulation::select(BodyHandle body) {
    for (const auto &agent : population_.agents())
        if (agent.active() && agent.body() == body) {
            selection_.choose(agent);
            return true;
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

void Simulation::place_agents(std::span<const BodyHandle> bodies, std::uint32_t seed) {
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

std::optional<BodyHandle> Simulation::selected_body() const {
    if (const auto index = selection_.index(population_.agents()))
        return population_.agents()[*index].body();
    return std::nullopt;
}

TickContext Simulation::tick_context(float dt, const PlayerControl &control, bool reciprocal_avoidance) {
    return {.dt = dt,
            .length_scale = length_scale_,
            .control = control,
            .tuning = tuning_,
            .reciprocal_avoidance = reciprocal_avoidance,
            .bodies = bodies_,
            .terrain = streamer_,
            .agents = population_.agents(),
            .walker = walker_,
            .record = record_,
            .passing = passing_adapter(),
            .flow_fields = &flow_fields_};
}

void Simulation::update(float dt, const PlayerControl &control) {
    validate(tuning_);
    record_.select(selected_body());
    record_.begin(bodies_.movers(), DiagnosticInputs::kept);
    TickContext context = tick_context(dt, control, reciprocal_avoidance_);
    tick_.run(context);
    avoidance_limited_ = context.avoidance_limited;
    smoothing_fallbacks_ += std::uint64_t(context.smoothing_fallbacks);
    route_plans_ += std::uint64_t(context.route_plans);
    field_builds_ += context.field_builds;
    if (!tuning_.paths.flow_fields)
        flow_fields_.clear();
    steering_inputs_ = {.dt = dt,
                        .reciprocal_avoidance = reciprocal_avoidance_,
                        .snapshot = std::move(context.snapshot),
                        .steered = std::move(context.steered)};
}

void Simulation::refill_record() {
    record_.select(selected_body());
    const PlayerControl no_input;
    TickContext context = tick_context(steering_inputs_.dt, no_input, steering_inputs_.reciprocal_avoidance);
    context.snapshot = std::move(steering_inputs_.snapshot);
    context.steered = std::move(steering_inputs_.steered);
    refill_.run(context);
    steering_inputs_.snapshot = std::move(context.snapshot);
    steering_inputs_.steered = std::move(context.steered);
}

bool Simulation::sketch_enter(Vec2 at, float radius, std::uint32_t seed) {
    Body mover;
    mover.motion = Motion::controlled;
    mover.position = at;
    mover.radius = radius;
    mover.friction = 0;
    for (const auto other : bodies_.movers())
        if (length(bodies_.body(other).position - at) < 2.3f * radius)
            return false;
    const std::size_t index = bodies_.moving_count();
    bodies_.add_mover(mover);
    population_.add(index, at, seed, bodies_);
    population_.agents().back().hold_on_arrival();
    population_.wake(scenario_area, bodies_);
    record_.forget();
    steering_inputs_ = {};
    return true;
}

void Simulation::sketch_leave(std::span<const BodyHandle> bodies) {
    if (bodies.empty())
        return;
    for (const auto body : bodies)
        passing_adapter().cancel(body, population_.agents());
    passing_adapter().end(population_.agents());
    bodies_.evict(bodies);
    population_.evict(bodies_, selection_);
    record_.forget();
    steering_inputs_ = {};
}

void Simulation::sketch_walls(const std::vector<Wall> &walls) {
    const auto fixed = [](Vec2 at, Vec2 half) {
        Body body;
        body.shape = Shape::box;
        body.motion = Motion::fixed;
        body.position = at;
        body.half_extents = half;
        return body;
    };
    std::vector<Body> obstacles{fixed({0, -14.5f}, {23, 0.5f}), fixed({0, 14.5f}, {23, 0.5f}),
                                fixed({-22.5f, 0}, {0.5f, 14}), fixed({22.5f, 0}, {0.5f, 14})};
    for (const auto &wall : walls)
        obstacles.push_back(fixed(wall.center, wall.half_size));
    streamer_.arrange(std::move(obstacles), scenario_area);
    streamer_.place(bodies_);
    population_.invalidate_routes();
    walker_.invalidate();
    record_.forget();
    steering_inputs_ = {};
}
}
