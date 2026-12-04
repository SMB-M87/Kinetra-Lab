#include "demo/world/tick.h"

#include <algorithm>
#include <cstdint>
#include <kinetra/simulation/math.h>
#include <optional>

namespace demo {
using namespace kinetra;
namespace {
/// Whether `body`, as a circle of its bounding radius plus the motion's clearance, can travel
/// straight to `waypoint` without touching loaded terrain: whether its route still leads
/// there from where it stands (NumericsSettings::replan_off_route).
bool way_clear(const Body &body, Vec2 waypoint, const TickContext &tick) {
    Body sweep;
    sweep.shape = Shape::circle;
    sweep.position = body.position;
    sweep.radius = bounding_radius(body) + tick.tuning.motion.clearance;
    const Vec2 extent{sweep.radius, sweep.radius};
    const auto &terrain = tick.terrain;
    for (const auto index : terrain.loaded_near(swept_box_bounds(body.position, waypoint, extent)))
        if (sweep_circle(sweep, waypoint, terrain.loaded()[index], tick.bodies.world().contact_settings))
            return false;
    return true;
}

/// Distance in world units within which legacy steering looks for other movers.
constexpr float legacy_neighbor_range = 6;
/// Speed in world units per second above which a steered body turns toward its travel.
constexpr float turning_speed = 0.1f;
/// First avoidance id of terrain bodies. Movers use their mover index as id, and the world
/// never holds this many bodies, so the two kinds cannot collide.
constexpr std::uint64_t terrain_avoidance_ids = std::uint64_t{1} << 32;

/// Turn rate in radians per second that turns `body` toward its direction of travel within
/// about 0.2 seconds, at most 5 radians per second either way.
float heading_turn_rate(const Body &body) {
    return std::clamp(kinetra::wrapped_angle(kinetra::atan2(body.velocity.y, body.velocity.x) - body.angle) /
                          0.2f,
                      -5.f, 5.f);
}

/// The acceleration of one body's local steering, and whether its avoidance could not meet
/// every constraint.
struct LocalSteering {
    Vec2 acceleration;
    bool limited{};
};

/// The steering of the mover at mover index `steered.mover` toward `steered.target` among the
/// snapshot's neighbors of `context`, and around nearby terrain when `steered.avoids_terrain`;
/// records its forces and aids. It reads only the context's length, avoidance model,
/// snapshot, bodies and terrain, so a replay on a context of kept inputs steers as the tick did.
LocalSteering local_acceleration(TickContext &context, const SteeredBody &steered) {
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
                                   : legacy_neighbor_range * context.length_scale;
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
            // Not cooperative: terrain never yields, the agent avoids it alone. A box keeps its
            // shape and angle, so the free space beside a long wall stays free; any other shape
            // is its bounding circle.
            const Body &obstacle = streamer.loaded()[index];
            AvoidanceAgent wall{terrain_avoidance_ids + static_cast<std::uint64_t>(index), obstacle.position,
                                Vec2{}, bounding_radius(obstacle), false};
            if (obstacle.shape == Shape::box) {
                wall.half_extents = obstacle.half_extents;
                wall.angle = obstacle.angle;
            }
            agents.push_back(wall);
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
        const AvoidanceAgent self{id, body.position, body.velocity, bounding_radius(body)};
        // reciprocal_steer_forces() returns reciprocal_steer()'s result bit for bit, and with it
        // the velocity the body wants and what it would do alone, for the aids and the recorded
        // forces.
        ReciprocalSteerForces parts;
        if (aided || record.records_forces())
            parts = reciprocal_steer_forces(self, target, agents, dt, steering, avoidance);
        else
            parts.result = reciprocal_steer(self, target, agents, dt, steering, avoidance);
        const auto &result = parts.result;
        if (aids) {
            aids->wanted = parts.desired;
            if (const auto contact = first_contact(self, agents, avoidance)) {
                const auto &neighbor = agents[contact->neighbor];
                Body outline;
                outline.position = contact->other;
                outline.radius = neighbor.radius;
                if (neighbor.half_extents.x > 0) {
                    outline.shape = Shape::box;
                    outline.half_extents = neighbor.half_extents;
                    outline.angle = neighbor.angle;
                }
                aids->encounter = EncounterAid{contact->time, contact->agent, neighbor.position, outline};
            }
        }
        if (record.records_forces()) {
            // Seek is what the agent would do alone, avoidance what its neighbors changed.
            record.set_forces(handle, SteerForces{.seek = parts.alone,
                                                  .separation = {},
                                                  .avoidance = result.acceleration - parts.alone,
                                                  .acceleration = result.acceleration,
                                                  .desired = parts.desired,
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
    const float scale = context.length_scale;
    steering.slow_radius = slow_radius * scale;
    steering.stop_radius = stop_radius * scale;
    steering.clearance = motion.clearance;
    steering.travel_speed = Steering{}.travel_speed * scale;
    // The rounding guards: in world units and scaled with the lengths, or, with the numerical
    // foundation's relative guards (#244), relative to the magnitudes they compare, unscaled
    // and ignored by Kinetra.
    const bool relative = motion.numerics.relative_guards;
    const auto tolerances = relative ? ToleranceMode::relative : ToleranceMode::absolute;
    steering.tolerances = tolerances;
    steering.min_avoidance_speed = Steering{}.min_avoidance_speed * (relative ? 1 : scale);
    steering.parallel_speed = Steering{}.parallel_speed * (relative ? 1 : scale);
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
    // A cell of 4 units, scaled with the simulation's lengths.
    tick.neighbors = SpatialGrid(4 * scale);
    tick.neighbors.rebuild(boxes);
    // The bodies the steering systems steer start the tick without acceleration and turn, so
    // with STEER AGENTS or STEER PLAYER switched off (Simulation::tick_systems) StepWorld does
    // not integrate the last tick's steering again: they coast. Those systems set both for
    // every such body, and nothing before them reads them, so with every system on this
    // changes nothing.
    BodyStore &world = context.bodies;
    // Before StepWorld and the passing adapter's sweeps, which read the world's contact guards.
    world.set_tolerances(tolerances);
    for (const auto &agent : context.agents)
        if (agent.active()) {
            auto &body = world.body(agent.body());
            body.acceleration = {};
            body.angular_velocity = 0;
        }
    auto &player = world.body(world.player());
    player.acceleration = {};
    player.angular_velocity = 0;
    AvoidanceSettings &avoidance = tick.avoidance;
    avoidance.max_speed = steering.max_speed;
    avoidance.max_acceleration = steering.max_acceleration;
    avoidance.clearance = steering.clearance;
    avoidance.horizon = motion.horizon;
    avoidance.passing_bias = motion.passing_bias;
    // An overlapping pair escapes within one update (Kinetra's default, zero), or, with the
    // rules in seconds (#244, S5), within one reference tick at every tick rate, so that a
    // finer tick does not ask for a faster escape. At 120 ticks per second the two are the
    // same float.
    avoidance.overlap_horizon = motion.numerics.rules_in_seconds ? reference_tick_seconds : 0.f;
    // Kinetra's tolerances are in world units: a speed scales with the lengths, a squared
    // speed with their square; relative, they are unscaled and ignored.
    const float guard_scale = relative ? 1 : scale;
    avoidance.tolerances = tolerances;
    avoidance.velocity_tolerance = AvoidanceSettings{}.velocity_tolerance * guard_scale;
    avoidance.disc_line_tolerance = AvoidanceSettings{}.disc_line_tolerance * guard_scale * guard_scale;
    avoidance.feasibility_tolerance = AvoidanceSettings{}.feasibility_tolerance * guard_scale;
    // A mover meets a terrain box as the box, rounded by the mover's radius and the clearance.
    avoidance.mixed_pairs = MixedPairs::shapes;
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
        const auto &body = tick.bodies.body(agent.body());
        if (tick.tuning.motion.numerics.replan_off_route && !agent.route().empty() &&
            !way_clear(body, agent.route().front(), tick))
            agent.replan_off_route();
        tick.targets[i] = agent.advance_navigation(tick.dt, body, tick.terrain.navigation(), tick.tuning);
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
        const auto steering = local_acceleration(tick, steered);
        if (steering.limited)
            ++tick.avoidance_limited;
        body.acceleration = steering.acceleration;
        body.angular_velocity = 0;
        if (length(body.velocity) > turning_speed * tick.length_scale)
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
        p.acceleration = local_acceleration(tick, steered).acceleration;
        tick.walker.arrive(p.position);
    } else {
        const float scale = tick.length_scale;
        p.acceleration =
            limited((normalized(control.direction) * (7 * scale) - p.velocity) / 0.15f, 25 * scale);
    }
    p.angular_velocity = (float(control.turn_left) - float(control.turn_right)) * 2;
    if (tick.walker.walking() && length(p.velocity) > turning_speed * tick.length_scale)
        p.angular_velocity = heading_turn_rate(p);
}

void StepWorld::run(TickContext &tick) {
    tick.bodies.step(tick.dt);
    if (!tick.tuning.motion.numerics.arrival_after_move)
        return;
    // Arrival reads the state the step left, before the next tick's script can command again.
    for (auto &agent : tick.agents)
        if (agent.active())
            agent.arrive(tick.bodies.body(agent.body()));
}

void ReplaySteering::run(TickContext &tick) const {
    for (const auto &steered : tick.steered)
        if (tick.record.diagnosed(tick.bodies.movers()[steered.mover]))
            local_acceleration(tick, steered);
}

} // namespace demo
