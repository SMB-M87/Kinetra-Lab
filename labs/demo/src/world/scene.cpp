#include "demo/world/scene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/random.h>
#include <random>
#include <stdexcept>
#include <utility>

namespace demo {
using namespace kinetra;
namespace {
/// Passing geometry in world units, for agents of 0.3 to 0.55 units: the gap kept between
/// two passing agents and before a goal, how far past the midpoint the exits lie, and the
/// extra room along the line a plan needs for both lane changes.
constexpr float passing_gap = 0.15f, passing_exit_offset = 0.3f, passing_formation_room = 0.6f;
/// Distance from a lane target, in world units, within which an agent has reached it.
constexpr float passing_arrival_distance = 0.3f;
/// Share of the top speed below which an agent at a lane target counts as standing there.
/// Steering slows down within slow_radius, so an agent passes this well before it stops.
constexpr float passing_stop_fraction = 0.25f;
/// Share of the distance of one tick at the speed limit by which the participants of a plan
/// must come closer to their targets, together, to count as progressing.
constexpr float passing_progress_fraction = 0.05f;
/// Ticks between two predicted positions of another mover in the lane guard.
constexpr int passing_sample_ticks = 4;
/// Seconds the lane ahead of a waiting agent stays clear before it drives on; the longest
/// wait and the longest stretch without progress; and the pause before a pair whose plan
/// failed may plan again.
constexpr float passing_resume_seconds = 0.33f, passing_timeout_seconds = 4, passing_retry_seconds = 1;

} // namespace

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
    end_passing();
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
    end_passing();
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
        replan_after(passing_coordinator_.cancel(agent.body_id()));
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
        replan_after(passing_coordinator_.cancel(agents_[index].body_id()));
}

void Scene::place_agents(std::span<const std::size_t> bodies, std::uint32_t seed) {
    std::vector<bool> taken(bodies_.moving_count());
    for (auto id : bodies) {
        if (id >= bodies_.moving_count() || id == bodies_.player() || taken[id])
            throw std::invalid_argument("Placed agents need distinct moving bodies other than the player");
        taken[id] = true;
    }
    end_passing();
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
    if (passing_ && !passing)
        end_passing();
    passing_ = passing;
}

void Scene::end_passing() {
    replan_after(passing_coordinator_.clear());
}

void Scene::replan_after(std::span<const PassingEvent> events) {
    for (const auto &event : events)
        if (event.kind == PassingEventKind::ended)
            for (auto id : event.movers)
                for (auto &agent : agents_)
                    if (agent.body_id() == id)
                        agent.invalidate_route();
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
    passing_events_.clear();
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
                        .record = record_,
                        .scene = *this};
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
void Scene::CoordinatePassing::run(TickContext &tick) {
    if (tick.scene.passing_)
        tick.scene.coordinate_passing(tick.dt, tick.snapshot, tick.targets);
}

void Scene::coordinate_passing(float dt, const TickSnapshot &tick, std::vector<Vec2> &targets) {
    const MotionTuning &motion = tuning_.motion;
    // The coordinator counts in ticks: speeds become world units per tick.
    const float speed = motion.max_speed * dt;
    const double ticks_per_second = 1.0 / dt;
    const PassingCoordination settings{.margins = {passing_gap, passing_exit_offset, passing_formation_room},
                                       .prediction = {speed, motion.max_acceleration * dt * dt,
                                                      static_cast<int>(std::ceil(motion.horizon / dt)),
                                                      passing_sample_ticks},
                                       .clearance = {motion.clearance, motion.clearance},
                                       .arrival_distance = passing_arrival_distance,
                                       .stop_speed = speed * passing_stop_fraction,
                                       .resume_steps = ticks_in(passing_resume_seconds, ticks_per_second),
                                       .timeout_steps = ticks_in(passing_timeout_seconds, ticks_per_second),
                                       .retry_steps = ticks_in(passing_retry_seconds, ticks_per_second),
                                       .progress_distance = speed * passing_progress_fraction};
    // Every moving body takes part: the player and the props as movers that never join a
    // plan, standing while slow, and sleeping agents as standing ones.
    std::vector<PassingMover> movers(bodies_.moving_count());
    for (std::size_t id = 0; id < bodies_.moving_count(); ++id) {
        auto &mover = movers[id];
        mover.body = tick.bodies[id];
        mover.body.velocity = mover.body.velocity * dt;
        mover.state = length(mover.body.velocity) < settings.stop_speed ? PassingMoverState::standing
                                                                        : PassingMoverState::busy;
    }
    for (std::size_t i = 0; i < agents_.size(); ++i) {
        const auto &agent = agents_[i];
        auto &mover = movers[agent.body_id()];
        mover.destination = agent.goal();
        if (!agent.active()) {
            mover.state = PassingMoverState::standing;
            continue;
        }
        // Only commanded travel passes: a wanderer's next leg is too short and too random
        // for an agreement about lanes.
        mover.state = agent.wandering() ? PassingMoverState::busy : PassingMoverState::free;
        if (mover.state == PassingMoverState::free)
            mover.heading = normalized(targets[i] - mover.body.position);
    }
    const auto lanes_clear = [this](std::size_t, Vec2 from, Vec2 to, Vec2 half_extents) {
        Body sweep;
        sweep.shape = Shape::box;
        sweep.position = from;
        sweep.half_extents = half_extents;
        for (auto index : streamer_.loaded_near(swept_box_bounds(from, to, half_extents)))
            if (sweep_translation(sweep, to, streamer_.loaded()[index]))
                return false;
        return true;
    };
    passing_events_ = passing_coordinator_.step(movers, settings, lanes_clear);
    replan_after(passing_events_);
    for (std::size_t i = 0; i < agents_.size(); ++i)
        if (const auto target = passing_coordinator_.target(agents_[i].body_id()))
            targets[i] = target->point;
}
} // namespace demo
