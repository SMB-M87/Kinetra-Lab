#include "demo/world/tick.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <kinetra/simulation/math.h>
#include <optional>

namespace demo {
using namespace kinetra;
namespace {
/// Distance in world units within which legacy steering looks for other movers.
constexpr float legacy_neighbor_range = 6;
/// First avoidance id of terrain circles. Movers use their mover index as id, and the world
/// never holds this many bodies, so the two kinds cannot collide.
constexpr std::uint64_t terrain_avoidance_ids = std::uint64_t{1} << 32;
/// Largest number of circles that stand in for one terrain box in reciprocal avoidance.
constexpr std::size_t max_box_circles = 6;

/// Appends to `circles` the circles that cover terrain body `obstacle`, for reciprocal
/// avoidance, which knows moving circles but no rotated boxes. A circle stands for itself.
/// A box becomes a row of equal circles along its long side: as many as the short side fits
/// into the long one, at most max_box_circles, each just large enough to cover its part of
/// the box. One bounding circle would also block the free space beside a long wall. Any
/// other shape gets its bounding circle.
void append_avoidance_circles(const Body &obstacle, std::vector<Circle> &circles) {
    if (obstacle.shape == Shape::circle) {
        circles.push_back({obstacle.position, obstacle.radius});
        return;
    }
    if (obstacle.shape != Shape::box) {
        circles.push_back({obstacle.position, bounding_radius(obstacle)});
        return;
    }
    const Vec2 half = obstacle.half_extents;
    const float long_half = std::max(half.x, half.y), short_half = std::min(half.x, half.y);
    const Vec2 long_axis = rotated(half.x >= half.y ? Vec2{1, 0} : Vec2{0, 1}, obstacle.angle);
    // The float clamp also keeps a degenerate ratio (infinite for a zero short side) in range.
    const auto count = static_cast<std::size_t>(
        std::clamp(std::ceil(long_half / short_half), 1.f, static_cast<float>(max_box_circles)));
    // Each circle covers a part of the box that is `part_half` long and `short_half` wide,
    // both measured from the circle's center, so it reaches the corners of that part.
    const float part_half = long_half / static_cast<float>(count);
    const float radius = length(Vec2{short_half, part_half});
    for (std::size_t i = 0; i < count; ++i)
        circles.push_back(
            {obstacle.position + long_axis * (part_half * static_cast<float>(2 * i + 1) - long_half),
             radius});
}
/// Turn rate in radians per second that turns `body` toward its direction of travel within
/// about 0.2 seconds, at most 5 radians per second either way.
float heading_turn_rate(const Body &body) {
    return std::clamp(kinetra::wrapped_angle(kinetra::atan2(body.velocity.y, body.velocity.x) - body.angle) /
                          0.2f,
                      -5.f, 5.f);
}

/// What the local steering of one tick reads and where it records: the parts of a
/// TickContext, or of kept SteeringInputs when record_steering() fills the record again.
struct SteeringScope {
    float dt;
    bool reciprocal_avoidance;
    TickSnapshot &snapshot;
    const BodyStore &bodies;
    const TerrainStreamer &terrain;
    SteeringRecord &record;
};

SteeringScope scope_of(TickContext &context) {
    return {context.dt,    context.reciprocal_avoidance, context.snapshot, context.bodies, context.terrain,
            context.record};
}

/// The acceleration of one body's local steering, and whether its avoidance could not meet
/// every constraint.
struct LocalSteering {
    Vec2 acceleration;
    bool limited{};
};

/// The steering of the mover at mover index `body.mover` toward `body.target` among the
/// snapshot's neighbors, and around nearby terrain when `body.avoids_terrain`; records its
/// forces and aids.
LocalSteering local_acceleration(const SteeringScope &context, const SteeredBody &steered) {
    const std::size_t id = steered.mover;
    const Vec2 target = steered.target;
    const float dt = context.dt;
    TickSnapshot &tick = context.snapshot;
    SteeringRecord &record = context.record;
    const TerrainStreamer &streamer = context.terrain;
    const Steering &steering = tick.steering;
    const AvoidanceSettings &avoidance = tick.avoidance;
    const auto &body = tick.bodies[id];
    const BodyHandle handle = context.bodies.movers()[id];
    const bool player = handle == context.bodies.player();
    std::vector<Body> obstacles;
    std::vector<AvoidanceAgent> agents;
    const bool reciprocal = context.reciprocal_avoidance && !player;
    const float range = reciprocal ? bounding_radius(body) + tick.largest_radius +
                                         (avoidance.max_speed + tick.largest_speed) * avoidance.horizon
                                   : legacy_neighbor_range;
    const Vec2 reach{range, range};
    for (auto other : tick.neighbors.query({body.position - reach, body.position + reach}))
        // Terrain clearance is handled by the swept route. Local avoidance
        // handles movers without fighting planned static-obstacle corners. Only
        // an agent without a route adds terrain below.
        if (other != id) {
            if (reciprocal) {
                const auto &neighbor = tick.bodies[other];
                agents.push_back({other, neighbor.position, neighbor.velocity, bounding_radius(neighbor),
                                  tick.cooperative[other]});
            } else {
                obstacles.push_back(tick.bodies[other]);
            }
        }
    // Terrain stands still, so only the body's own travel within the time that its avoidance
    // model looks ahead decides which terrain can matter.
    const float terrain_range = steered.avoids_terrain
                                    ? bounding_radius(body) + steering.clearance +
                                          std::max(steering.max_speed, length(body.velocity)) *
                                              (reciprocal ? avoidance.horizon : steering.lookahead)
                                    : 0.f;
    if (steered.avoids_terrain) {
        const Vec2 terrain_reach{terrain_range, terrain_range};
        for (auto index :
             streamer.loaded_near({body.position - terrain_reach, body.position + terrain_reach})) {
            if (!reciprocal) {
                obstacles.push_back(streamer.loaded()[index]);
                continue;
            }
            auto &terrain_circles = tick.terrain_circles;
            terrain_circles.clear();
            append_avoidance_circles(streamer.loaded()[index], terrain_circles);
            const std::uint64_t first_id =
                terrain_avoidance_ids + static_cast<std::uint64_t>(index) * max_box_circles;
            for (std::size_t part = 0; part < terrain_circles.size(); ++part)
                // Not cooperative: terrain never yields, the agent avoids it alone.
                agents.push_back({first_id + part, terrain_circles[part].center, Vec2{},
                                  terrain_circles[part].radius, false});
        }
    }
    const bool aided = record.aided(handle);
    MotionAids *aids = nullptr;
    if (aided) {
        aids = &record.start_aids(handle);
        aids->position = body.position;
        aids->range = range;
        aids->terrain_range = terrain_range;
        for (const auto &agent : agents)
            aids->sensed.push_back({agent.position, agent.radius});
        for (const auto &obstacle : obstacles)
            aids->sensed.push_back({obstacle.position, bounding_radius(obstacle)});
    }
    if (reciprocal) {
        // steer_forces() returns steer()'s acceleration bit for bit, and with it the velocity
        // the body wants, for the aids and the recorded forces.
        const auto seek =
            aided || record.records_forces() ? steer_forces(body, target, {}, steering) : SteerForces{};
        const auto preferred =
            body.velocity +
            (aided || record.records_forces() ? seek.acceleration : steer(body, target, {}, steering)) *
                steering.response_time;
        const AvoidanceAgent self{id, body.position, body.velocity, bounding_radius(body)};
        const auto result = avoid_collisions(self, preferred, agents, dt, avoidance);
        if (aids) {
            aids->wanted = seek.desired;
            if (const auto contact = first_contact(self, agents, avoidance)) {
                const auto &neighbor = agents[contact->neighbor];
                Body outline;
                outline.position = contact->other;
                outline.radius = neighbor.radius;
                aids->encounter = EncounterAid{contact->time, contact->agent, neighbor.position, outline};
            }
        }
        if (record.records_forces()) {
            // Seek is what the agent would do alone, avoidance what its neighbors changed.
            const auto alone = avoid_collisions(self, preferred, {}, dt, avoidance).acceleration;
            record.set_forces(handle, SteerForces{.seek = alone,
                                                  .separation = {},
                                                  .avoidance = result.acceleration - alone,
                                                  .acceleration = result.acceleration,
                                                  .desired = seek.desired,
                                                  .encounter = std::nullopt});
        }
        return {result.acceleration, !result.feasible};
    }
    auto settings = steering;
    if (!player) {
        settings.separation_radius = tick.separation_radius;
        settings.separation_weight = tick.separation_weight;
    }
    if (!record.records_forces() && !aids)
        return {steer(body, target, obstacles, settings)};
    // The same acceleration as steer(), with its parts for the FORCES layer and the aids.
    const auto forces = steer_forces(body, target, obstacles, settings);
    if (record.records_forces())
        record.set_forces(handle, forces);
    if (aids) {
        aids->wanted = forces.desired;
        if (forces.encounter) {
            Body outline = obstacles[forces.encounter->neighbor];
            outline.position = forces.encounter->other;
            aids->encounter = EncounterAid{forces.encounter->time, forces.encounter->agent,
                                           obstacles[forces.encounter->neighbor].position, outline};
        }
    }
    return {forces.acceleration};
}
} // namespace

void PrepareTick::run(TickContext &context) {
    const MotionTuning &motion = context.tuning.motion;
    TickSnapshot &tick = context.snapshot;
    Steering &steering = tick.steering;
    steering.max_speed = motion.max_speed;
    steering.max_acceleration = motion.max_acceleration;
    steering.response_time = motion.response_time;
    steering.lookahead = motion.lookahead;
    steering.slow_radius = slow_radius;
    steering.stop_radius = stop_radius;
    steering.clearance = motion.clearance;
    tick.separation_radius = motion.separation_radius;
    tick.separation_weight = motion.separation_weight;
    const BodyStore &store = context.bodies;
    tick.bodies.clear();
    for (const auto mover : store.movers())
        tick.bodies.push_back(store.body(mover));
    tick.cooperative.assign(store.moving_count(), false);
    for (const auto &agent : context.agents) {
        const std::size_t mover = store.mover_index(agent.body());
        tick.cooperative[mover] = agent.active();
        if (!agent.active()) {
            auto &body = tick.bodies[mover];
            body.motion = Motion::fixed;
            body.velocity = {};
            body.angular_velocity = 0;
        }
    }
    std::vector<Aabb> boxes;
    tick.largest_radius = 0;
    tick.largest_speed = steering.max_speed;
    for (std::size_t id = 0; id < context.bodies.moving_count(); ++id) {
        boxes.push_back(bounds(tick.bodies[id]));
        tick.largest_radius = std::max(tick.largest_radius, bounding_radius(tick.bodies[id]));
        tick.largest_speed = std::max(tick.largest_speed, length(tick.bodies[id].velocity));
    }
    tick.neighbors.rebuild(boxes);
    AvoidanceSettings &avoidance = tick.avoidance;
    avoidance.max_speed = steering.max_speed;
    avoidance.max_acceleration = steering.max_acceleration;
    avoidance.clearance = steering.clearance;
    avoidance.horizon = motion.horizon;
    avoidance.passing_bias = motion.passing_bias;
}

void NavigateAgents::run(TickContext &tick) {
    // A sleeping agent's body sleeps in the world: StepWorld's step takes it as a fixed
    // collision obstacle and leaves every field of it as it was, so gravity, impulses and
    // timers cannot advance it. The flag follows the agent's activity here, at every tick,
    // because streaming wakes, puts to sleep and adds agents between ticks.
    // Navigation reads only the agent's own body and steering only the tick's snapshot, so
    // all targets can be known before passing replaces some of them.
    tick.targets.assign(tick.agents.size(), Vec2{});
    for (std::size_t i = 0; i < tick.agents.size(); ++i) {
        auto &agent = tick.agents[i];
        if (!agent.active()) {
            tick.bodies.sleep(agent.body());
            continue;
        }
        tick.bodies.wake(agent.body());
        tick.targets[i] = agent.advance_navigation(tick.dt, tick.bodies.body(agent.body()),
                                                   tick.terrain.navigation(), tick.tuning);
    }
}

void SteerAgents::run(TickContext &tick) {
    for (std::size_t i = 0; i < tick.agents.size(); ++i) {
        const auto &agent = tick.agents[i];
        if (!agent.active())
            continue;
        auto &body = tick.bodies.body(agent.body());
        // A route keeps its own clearance from terrain; an agent without one relies on
        // local avoidance to stay clear of it. A holding agent also has no route back if a
        // neighbor pushes it.
        const auto &steered =
            tick.steered.emplace_back(SteeredBody{tick.bodies.mover_index(agent.body()), tick.targets[i],
                                                  agent.steers_without_route() || agent.holding()});
        const auto steering = local_acceleration(scope_of(tick), steered);
        if (steering.limited)
            tick.record.count_limited();
        body.acceleration = steering.acceleration;
        body.angular_velocity = 0;
        if (length(body.velocity) > 0.1f)
            body.angular_velocity = heading_turn_rate(body);
    }
}

void SteerPlayer::run(TickContext &tick) {
    const PlayerControl &control = tick.control;
    auto &p = tick.bodies.body(tick.bodies.player());
    tick.walker.yield_to(control);
    if (tick.walker.walking()) {
        const Vec2 target = tick.walker.advance(p.position, tick.dt, tick.terrain.navigation());
        const auto &steered = tick.steered.emplace_back(
            SteeredBody{tick.bodies.mover_index(tick.bodies.player()), target, false});
        p.acceleration = local_acceleration(scope_of(tick), steered).acceleration;
        tick.walker.arrive(p.position);
    } else {
        p.acceleration = limited((normalized(control.direction) * 7 - p.velocity) / 0.15f, 25);
    }
    p.angular_velocity = (float(control.turn_left) - float(control.turn_right)) * 2;
    if (tick.walker.walking() && length(p.velocity) > 0.1f)
        p.angular_velocity = heading_turn_rate(p);
}

void StepWorld::run(TickContext &tick) {
    tick.bodies.step(tick.dt);
}

void record_steering(SteeringInputs &inputs, const BodyStore &bodies, const TerrainStreamer &terrain,
                     SteeringRecord &record) {
    const SteeringScope scope{inputs.dt, inputs.reciprocal_avoidance, inputs.snapshot, bodies, terrain,
                              record};
    for (const auto &steered : inputs.steered)
        if (record.records_forces() || record.aided(bodies.movers()[steered.mover]))
            local_acceleration(scope, steered);
}

} // namespace demo
