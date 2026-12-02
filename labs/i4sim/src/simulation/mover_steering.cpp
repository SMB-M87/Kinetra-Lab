#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/steering.h>

#include <cmath>

namespace i4sim::detail {
using namespace kinetra;

void ChooseTarget::run(MoverStep &step) const {
    const auto &tick = step.tick;
    const auto &goals = tick.goals;
    const auto &motion = goals.motion;
    const std::size_t i = step.mover;
    const auto &m = goals.fleet.movers[i];
    const auto &control = goals.fleet.controls[i];
    // Admission runs after route preparation and can reserve a new exit.
    const bool make_way_stop = m.goal == GoalKind::making_way && !MakeWay::traffic_clear(goals, m, m.route);
    const auto clearing =
        i < tick.clearing.size() && !control && !make_way_stop ? tick.clearing[i] : std::nullopt;
    step.target = make_way_stop ? m.body.position
                  : control     ? control->target
                  : clearing    ? m.body.position + *clearing * (motion.speed * motion.horizon)
                                : m.route.front();
    step.arrival = !clearing && (make_way_stop || (control ? control->arrival : m.route.size() == 1));
    step.controlled = make_way_stop || control.has_value();
}

void MoverSteering::begin_tick(std::size_t movers) {
    avoidance_limited_ = 0;
    if (aided_ != AidedMovers::none)
        aids_.assign(movers, std::nullopt);
    valid_agents_.resize(movers);
}

void MoverSteering::run(MoverStep &step) {
    const auto &goals = step.tick.goals;
    const std::size_t index = step.mover;
    auto &m = goals.fleet.movers[index];
    // The mover as the snapshot holds it, which is how its neighbors see it.
    const Body &start = step.tick.snapshot[index];
    const auto &around = *step.around;
    const Vec2 target = step.target;
    const bool arrival = step.arrival;
    const auto &motion = goals.motion;
    const PrioritySteering settings{
        .max_speed = motion.speed,
        .max_acceleration = motion.force,
        .arrival_radius = length(m.body.half_extents * 2) * 0.45f,
        .border_distance = border_distance_mm,
        .border_strength = motion.border_strength,
        .border_lookahead = motion.border_lookahead,
        .prediction_steps = int(std::ceil(motion.horizon)),
        .prediction_step = 1,
        .safety_multiplier = 1.025f,
        .response_time = motion.response_time,
        .push_acceleration = motion.push_acceleration,
    };
    // Validated once for the three steering calls below, as the neighbors are.
    auto &agent = valid_agents_[index];
    assign_valid(agent, m.body);
    MoverAids *aids = nullptr;
    if (aided_ == AidedMovers::all || (aided_ == AidedMovers::selected && aided_mover_ == index)) {
        aids = &aids_[index].emplace();
        aids->position = m.body.position;
        aids->range = around.reach;
        aids->border_range = around.border_limit;
        aids->movers = around.neighbor_ids;
        aids->borders = around.border_ids;
    }
    // The neighbor of a solver's encounter, by its index in the span the solver took.
    const auto encounter = [&](const kinetra::Encounter &found, std::size_t neighbor) {
        return MoverEncounter{neighbor, found.time, found.agent, found.other};
    };
    // Only Original moves by priority steering's acceleration; the other profiles take its
    // collision force alone, unless a view shows the rest or the aids need its wanted velocity.
    if (diagnose_forces_ || aids || motion.settings.profile == SteeringProfile::original)
        m.forces = priority_steer(agent, target, around.neighbors, around.edges, settings, arrival);
    else {
        m.forces = {};
        m.forces.collision = overlap_recovery(agent, around.neighbors, motion.push_acceleration);
    }
    if (aids) {
        aids->wanted = m.forces.desired;
        if (motion.settings.profile == SteeringProfile::original && m.forces.encounter)
            aids->encounter =
                encounter(*m.forces.encounter, around.neighbor_ids[m.forces.encounter->neighbor]);
    }
    if (motion.settings.profile == SteeringProfile::original)
        return;
    Steering recovery;
    recovery.max_speed = motion.speed;
    recovery.max_acceleration = motion.force;
    recovery.response_time = motion.response_time;
    recovery.slow_radius = arrival ? settings.arrival_radius : 3;
    recovery.stop_radius = 0.01f;
    recovery.lookahead = motion.horizon;
    recovery.clearance = clearance_mm;
    recovery.rectangular_clearance = true;
    recovery.travel_speed = motion.travel_speed;
    bool avoidance_limited = false;
    if (motion.settings.profile == SteeringProfile::reciprocal) {
        AvoidanceSettings avoidance;
        avoidance.max_speed = motion.speed;
        avoidance.max_acceleration = motion.force;
        avoidance.horizon = motion.horizon;
        avoidance.clearance = recovery.clearance;
        avoidance.overlap_horizon = motion.reaction;
        avoidance.passing_bias = motion.passing_bias;
        // steer_forces() returns steer()'s acceleration bit for bit, and with it the wanted
        // velocity of the aids.
        if (aids) {
            const auto seek = kinetra::steer_forces(start, target, {}, recovery);
            m.forces.seek = seek.acceleration;
            aids->wanted = seek.desired;
        } else {
            m.forces.seek = kinetra::steer(start, target, {}, recovery);
        }
        const auto preferred = start.velocity + m.forces.seek;
        // i4sim velocities and accelerations are per step: one control step is dt = 1.
        const kinetra::AvoidanceAgent self{index, start.position,    start.velocity, bounding_radius(start),
                                           true,  start.half_extents};
        const auto result = avoid_collisions(self, preferred, around.agents, 1, avoidance);
        if (aids)
            if (const auto contact = kinetra::first_contact(self, around.agents, avoidance))
                aids->encounter = encounter(*contact, std::size_t(around.agents[contact->neighbor].id));
        m.forces.acceleration = result.acceleration;
        m.forces.predictive = result.acceleration - m.forces.seek;
        avoidance_limited = !result.feasible;
    } else if (motion.settings.profile == SteeringProfile::experimental_rvo) {
        m.forces.acceleration = tangent_steer(m.body, target, plain_neighbors(around), motion.speed,
                                              motion.force, motion.horizon, arrival, motion.response_time);
    } else if (aids) {
        // The same acceleration as steer(), with the encounter and the wanted velocity.
        const auto steered = kinetra::steer_forces(agent, target, around.neighbors, recovery);
        m.forces.acceleration = steered.acceleration;
        aids->wanted = steered.desired;
        if (steered.encounter)
            aids->encounter = encounter(*steered.encounter, around.neighbor_ids[steered.encounter->neighbor]);
    } else {
        m.forces.acceleration = kinetra::steer(agent, target, around.neighbors, recovery);
    }
    if (length(m.forces.collision) > 0)
        m.forces.acceleration = limited(m.forces.collision, motion.force);
    const auto acceleration = m.forces.acceleration;
    m.forces.acceleration = constrain_borders(agent, acceleration, around.edges, settings);
    m.forces.border = m.forces.acceleration - acceleration;
    if (motion.settings.profile == SteeringProfile::reciprocal &&
        (avoidance_limited || length(m.forces.collision) > 0 || length(m.forces.border) > 0.00001f))
        ++avoidance_limited_;
}

const std::vector<Body> &MoverSteering::plain_neighbors(const Surroundings &around) {
    plain_neighbors_.clear();
    for (const auto &neighbor : around.neighbors)
        plain_neighbors_.push_back(neighbor.body());
    return plain_neighbors_;
}
} // namespace i4sim::detail
