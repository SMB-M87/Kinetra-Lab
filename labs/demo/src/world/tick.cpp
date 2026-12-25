#include "demo/world/tick.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <kinetra/simulation/math.h>
#include <optional>

namespace demo {
using namespace kinetra;
namespace {
constexpr float legacy_neighbor_range = 6;
constexpr float turning_speed = 0.1f;
constexpr std::uint64_t terrain_avoidance_ids = std::uint64_t{1} << 32;

float heading_turn_rate(const Body &body) {
    return std::clamp(kinetra::wrapped_angle(kinetra::atan2(body.velocity.y, body.velocity.x) - body.angle) /
                          0.2f,
                      -5.f, 5.f);
}

struct LocalSteering {
    Vec2 acceleration;
    bool limited{};
};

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
    const float range = reciprocal
                            ? std::max(bounding_radius(body) + tick.largest_radius +
                                           (avoidance.max_speed + tick.largest_speed) * avoidance.horizon,
                                       2 * tick.guarantee_reach)
                            : legacy_neighbor_range * context.length_scale;
    const Vec2 reach{range, range};
    for (auto other : tick.neighbors.query({body.position - reach, body.position + reach}))
        if (other != id) {
            if (reciprocal) {
                const auto &neighbor = tick.bodies[other];
                agents.push_back({other, neighbor.position, neighbor.velocity, bounding_radius(neighbor),
                                  tick.cooperative[other]});
            } else {
                obstacles.push_back(tick.bodies[other]);
            }
        }
    const float terrain_range = steered.avoids_terrain
                                    ? std::max(bounding_radius(body) + steering.clearance +
                                                   std::max(steering.max_speed, length(body.velocity)) *
                                                       (reciprocal ? avoidance.horizon : steering.lookahead),
                                               tick.guarantee_reach + steering.clearance)
                                    : 0.f;
    if (steered.avoids_terrain) {
        const Vec2 terrain_reach{terrain_range, terrain_range};
        for (auto index :
             streamer.loaded_near({body.position - terrain_reach, body.position + terrain_reach})) {
            if (!reciprocal) {
                obstacles.push_back(streamer.loaded()[index]);
                continue;
            }
            const Body &obstacle = streamer.loaded()[index];
            AvoidanceAgent wall{terrain_avoidance_ids + static_cast<std::uint64_t>(index), obstacle.position,
                                Vec2{}, bounding_radius(obstacle), false};
            if (obstacle.shape == Shape::box) {
                wall.half_extents = obstacle.half_extents;
                wall.angle = obstacle.angle;
            }
            wall.hard_only = steered.terrain_hard_only;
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
        ReciprocalSteerForces parts;
        if (steered.velocity) {
            parts.desired = parts.preferred = *steered.velocity;
            parts.result = avoid_collisions(self, *steered.velocity, agents, dt, avoidance);
            if (aided || record.records_forces())
                parts.alone = avoid_collisions(self, *steered.velocity, {}, dt, avoidance).acceleration;
        } else if (aided || record.records_forces())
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
}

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
    steering.tolerances = ToleranceMode::relative;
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
    tick.neighbors = SpatialGrid(4 * scale);
    tick.neighbors.rebuild(boxes);
    BodyStore &world = context.bodies;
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
    avoidance.overlap_horizon = reference_tick_seconds;
    avoidance.tolerances = ToleranceMode::relative;
    avoidance.mixed_pairs = MixedPairs::shapes;
    const GeometrySettings &geometry = motion.geometry;
    avoidance.predicates = geometry.exact_predicates ? Predicates::exact : Predicates::filtered;
    world.set_rotational_sweep(geometry.rotational_sweep ? RotationalSweep::on : RotationalSweep::off);
    const bool guaranteed = context.reciprocal_avoidance && geometry.guaranteed_avoidance;
    avoidance.guarantee = guaranteed ? AvoidanceGuarantee::hard : AvoidanceGuarantee::off;
    avoidance.mutation = geometry.guarantee_mutation;
    avoidance.displacement = guaranteed ? StepDisplacement::world_step : StepDisplacement::end_velocity;
    tick.guarantee_reach = 0;
    if (guaranteed)
        for (std::size_t id = 0; id < tick.bodies.size(); ++id) {
            const Body &body = tick.bodies[id];
            const AvoidanceAgent agent{id, body.position, body.velocity, bounding_radius(body),
                                       tick.cooperative[id]};
            const Aabb reach = guarantee_bounds(agent, context.dt, avoidance);
            tick.guarantee_reach =
                std::max({tick.guarantee_reach, body.position.x - reach.min.x, body.position.y - reach.min.y,
                          reach.max.x - body.position.x, reach.max.y - body.position.y});
        }
}

namespace {
RoutePlanning planning_of(TickContext &tick) {
    return route_planning(tick.terrain.navigation(), tick.terrain.corridor_grid(), tick.tuning.paths,
                          tick.tuning.motion, tick.length_scale, &tick.smoothing_fallbacks, &tick.route_plans,
                          &tick.route_searches);
}
}

void NavigateAgents::run(TickContext &tick) {
    tick.targets.assign(tick.agents.size(), Vec2{});
    const ContactSettings &contact = tick.bodies.world().contact_settings;
    BodySweep sweep;
    RoutePlanning planning = planning_of(tick);
    if (planning.pursuit)
        planning.body_clear = std::cref(sweep);
    const PathSettings &paths = tick.tuning.paths;
    std::vector<std::optional<FlowGuide>> guides;
    std::vector<std::size_t> traveller_of(tick.agents.size(), tick.agents.size());
    if (paths.flow_fields && tick.flow_fields) {
        std::vector<FlowTraveller> travellers;
        for (std::size_t i = 0; i < tick.agents.size(); ++i) {
            const auto &agent = tick.agents[i];
            if (!agent.active() || agent.holding() || agent.wandering())
                continue;
            traveller_of[i] = travellers.size();
            travellers.push_back({tick.bodies.body(agent.body()).position, agent.goal()});
        }
        tick.field_builds += tick.flow_fields->update(
            tick.terrain.navigation(), tick.terrain.corridor_grid(), tick.terrain.navigation_area(),
            tick.terrain.navigation_revision(), travellers, paths.flow_field_agents,
            paths.flow_field_radius * tick.length_scale, guides);
    }
    for (std::size_t i = 0; i < tick.agents.size(); ++i) {
        auto &agent = tick.agents[i];
        if (!agent.active()) {
            tick.bodies.sleep(agent.body());
            continue;
        }
        tick.bodies.wake(agent.body());
        const auto &body = tick.bodies.body(agent.body());
        if (!agent.route().empty() &&
            !tick.terrain.way_clear(bounding_radius(body) + tick.tuning.motion.clearance, body.position,
                                    agent.route().front(), contact))
            agent.replan_off_route();
        if (planning.pursuit)
            sweep = tick.terrain.body_clear(body, contact);
        const FlowGuide *guide =
            traveller_of[i] < guides.size() && guides[traveller_of[i]] ? &*guides[traveller_of[i]] : nullptr;
        tick.targets[i] = agent.advance_navigation(tick.dt, body, planning, tick.tuning, guide);
    }
}

void SteerAgents::run(TickContext &tick) {
    for (std::size_t i = 0; i < tick.agents.size(); ++i) {
        const auto &agent = tick.agents[i];
        if (!agent.active())
            continue;
        auto &body = tick.bodies.body(agent.body());
        const bool own_terrain = agent.steers_without_route() || agent.holding();
        const bool guaranteed = tick.reciprocal_avoidance && tick.tuning.motion.geometry.guaranteed_avoidance;
        const auto &steered = tick.steered.emplace_back(
            SteeredBody{tick.bodies.mover_index(agent.body()), tick.targets[i], own_terrain || guaranteed,
                        guaranteed && !own_terrain,
                        i < tick.slot_velocities.size() ? tick.slot_velocities[i] : std::nullopt});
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
        RoutePlanning planning = planning_of(tick);
        if (planning.pursuit)
            planning.body_clear = tick.terrain.body_clear(p, tick.bodies.world().contact_settings);
        const Vec2 target = tick.walker.advance(p.position, tick.dt, planning);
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
    for (auto &agent : tick.agents)
        if (agent.active())
            agent.arrive(tick.bodies.body(agent.body()));
}

void ReplaySteering::run(TickContext &tick) const {
    for (const auto &steered : tick.steered)
        if (tick.record.diagnosed(tick.bodies.movers()[steered.mover]))
            local_acceleration(tick, steered);
}

}
