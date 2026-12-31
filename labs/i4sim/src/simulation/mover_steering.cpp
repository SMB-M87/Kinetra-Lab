#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/box_route.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/steering.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ranges>
#include <span>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
namespace {
constexpr float border_correction_epsilons = 128;
constexpr float wall_gap_roundings = 8;
constexpr std::uint64_t border_agent_id = std::uint64_t{1} << 32;
}

void ChooseTarget::run(MoverStep &step) const {
    const auto &tick = step.tick;
    const auto &goals = tick.goals;
    const auto &motion = goals.motion;
    const std::size_t i = step.mover;
    const auto &m = goals.fleet.movers[i];
    const auto &control = goals.fleet.controls[i];
    const bool make_way_stop =
        m.goal_source == GoalKind::making_way && !MakeWay::traffic_clear(goals, m, m.route.route());
    const auto clearing =
        i < tick.clearing.size() && !control && !make_way_stop ? tick.clearing[i] : std::nullopt;
    step.target = make_way_stop ? m.body.position
                  : control     ? control->target
                  : clearing    ? m.body.position + *clearing * (motion.speed * motion.horizon)
                                : m.route.route().front();
    step.arrival = !clearing && (make_way_stop || (control ? control->arrival : m.route.route().size() == 1));
    step.controlled = make_way_stop || control.has_value();
    if (step.arrival && !step.controlled)
        step.target = trip_end(goals.floor, motion, m.body, step.target);
}

void MoverSteering::begin_tick(std::size_t movers, const PerTickSettings &motion) {
    avoidance_limited_ = 0;
    record_.begin(std::views::iota(std::size_t{0}, movers),
                  keep_inputs_ ? DiagnosticInputs::kept : DiagnosticInputs::dropped);
    kept_.clear();
    if (keep_inputs_) {
        motion_ = motion;
        kept_.resize(movers);
    }
    valid_agents_.resize(movers);
    bound_by_.clear();
}

void MoverSteering::run(MoverStep &step) {
    const std::size_t index = step.mover;
    const auto &goals = step.tick.goals;
    auto &m = goals.fleet.movers[index];
    const Body &start = step.tick.snapshot[index];
    if (keep_inputs_)
        kept_[index] = {
            .steered = true, .body = m.body, .start = start, .target = step.target, .arrival = step.arrival};
    assign_valid(valid_agents_[index], m.body);
    const auto steered =
        steer(index, m, {m.body, start, step.target, step.arrival, *step.around, goals.motion});
    if (steered.limited)
        ++avoidance_limited_;
    if (steered.infeasible)
        ++infeasible_solves_;
    if (steered.unguarded)
        ++unguarded_solves_;
    step.infeasible = steered.infeasible;
    for (const auto id : steered.bound_by)
        if (id < border_agent_id)
            bound_by_.push_back({index, static_cast<std::size_t>(id)});
}

void MoverSteering::replay(std::vector<Mover> &movers, std::span<const Surroundings> around) {
    for (std::size_t i = 0; i < kept_.size() && i < movers.size() && i < around.size(); ++i)
        if (kept_[i].steered && record_.diagnosed(i)) {
            const auto &kept = kept_[i];
            assign_valid(valid_agents_[i], kept.body);
            steer(i, movers[i], {kept.body, kept.start, kept.target, kept.arrival, around[i], motion_});
        }
}

namespace {
MoverEncounter encounter(const kinetra::Encounter &found, std::size_t neighbor) {
    return MoverEncounter{neighbor, found.time, found.agent, found.other};
}
}

ProfileSteering profile_steering(SteeringProfile profile) {
    switch (profile) {
    case SteeringProfile::original:
        return OriginalSteering{};
    case SteeringProfile::experimental_rvo:
        return ExperimentalRvoSteering{};
    case SteeringProfile::reciprocal:
        return ReciprocalSteering{};
    case SteeringProfile::improved:
        break;
    }
    return ImprovedSteering{};
}

struct MoverSteering::Call {
    std::size_t index;
    Mover &m;
    const SteeringRead &read;
    PrioritySteering settings;
    const ValidBody &agent;
    MoverAids *aids;
    bool infeasible{}, unguarded{};
    std::vector<std::uint64_t> bound_by{};
};

MoverSteering::Steered MoverSteering::steer(std::size_t index, Mover &m, const SteeringRead &read) {
    const auto &around = read.around;
    const auto &motion = read.motion;
    Call call{.index = index,
              .m = m,
              .read = read,
              .settings =
                  {
                      .max_speed = motion.speed,
                      .max_acceleration = motion.acceleration_limit,
                      .arrival_radius = length(read.body.half_extents * 2) * 0.45f,
                      .border_distance = motion.scaled(border_distance_mm),
                      .border_strength = motion.border_strength,
                      .border_lookahead = motion.border_lookahead,
                      .prediction_steps = int(std::ceil(motion.horizon)),
                      .prediction_step = 1,
                      .safety_multiplier = 1.025f,
                      .response_time = motion.response_time,
                      .push_acceleration = motion.push_acceleration,
                      .push_range = motion.scaled(PrioritySteering{}.push_range),
                      .push_normal_distance = motion.scaled(PrioritySteering{}.push_normal_distance),
                  },
              .agent = valid_agents_[index],
              .aids = nullptr,
              .infeasible = false,
              .unguarded = false,
              .bound_by = {}};
    if (record_.aided(index)) {
        call.aids = &record_.start_aids(index);
        call.aids->position = read.body.position;
        call.aids->range = around.reach;
        call.aids->border_range = around.border_limit;
        call.aids->movers = around.neighbor_ids;
        call.aids->borders = around.border_ids;
    }
    const bool limited = std::visit([&](const auto &profile) { return steer_as(profile, call); },
                                    profile_steering(motion.settings.profile));
    return {limited, call.infeasible, call.unguarded, std::move(call.bound_by)};
}

bool MoverSteering::steer_as(const OriginalSteering &, Call &call) {
    auto &m = call.m;
    const auto &around = call.read.around;
    call.settings.response_time = call.read.motion.linear_response_time();
    m.forces = priority_steer(call.agent, call.read.target, around.neighbors, around.edges, call.settings,
                              call.read.arrival);
    if (call.aids) {
        call.aids->wanted = m.forces.desired;
        if (m.forces.encounter)
            call.aids->encounter =
                encounter(*m.forces.encounter, around.neighbor_ids[m.forces.encounter->neighbor]);
    }
    return false;
}

void MoverSteering::collision_force(Call &call) {
    auto &m = call.m;
    const auto &around = call.read.around;
    if (record_.records_forces() || call.aids)
        m.forces = priority_steer(call.agent, call.read.target, around.neighbors, around.edges, call.settings,
                                  call.read.arrival);
    else {
        m.forces = {};
        m.forces.collision =
            overlap_recovery(call.agent, around.neighbors, call.read.motion.push_acceleration,
                             call.settings.push_range, call.settings.push_normal_distance);
    }
    if (call.aids)
        call.aids->wanted = m.forces.desired;
}

namespace {
kinetra::AvoidanceAgent border_agent(std::size_t id, const Segment &edge, float gap) {
    const bool horizontal = edge.start.y == edge.end.y;
    const Vec2 half = (edge.end - edge.start) / 2;
    kinetra::AvoidanceAgent agent;
    agent.id = border_agent_id + id;
    agent.cooperative = false;
    agent.hard_only = true;
    agent.position = edge.start + half;
    agent.half_extents = horizontal ? Vec2{std::abs(half.x), gap} : Vec2{gap, std::abs(half.y)};
    agent.radius = length(agent.half_extents);
    return agent;
}
}

kinetra::AvoidanceSettings reciprocal_avoidance(const PerTickSettings &motion) {
    kinetra::AvoidanceSettings avoidance;
    avoidance.max_speed = motion.speed;
    avoidance.max_acceleration = motion.acceleration_limit;
    avoidance.horizon = motion.horizon;
    avoidance.clearance = motion.scaled(clearance_mm);
    avoidance.overlap_horizon = motion.reaction;
    avoidance.relaxation = motion.relaxation();
    avoidance.passing_bias = motion.passing_bias;
    avoidance.tolerances = motion.tolerances();
    avoidance.predicates =
        motion.settings.geometry.exact_predicates ? Predicates::exact : Predicates::filtered;
    avoidance.guarantee =
        guaranteed_avoidance(motion.settings) ? AvoidanceGuarantee::hard : AvoidanceGuarantee::off;
    avoidance.mutation = motion.settings.geometry.guarantee_mutation;
    return avoidance;
}

namespace {
float kept_free(const kinetra::AvoidanceAgent &standing, const kinetra::AvoidanceSettings &avoidance) {
    return guarantee_bounds(standing, 1, avoidance).max.x - standing.position.x - standing.half_extents.x;
}

Vec2 most_wall_gap(const FloorPlan &floor, const PerTickSettings &motion) {
    const float gap = motion.scaled(clearance_mm + border_gap_mm) + wall_gap_roundings * floor.same_point();
    return {gap, gap};
}

float guaranteed_wall_gap(const FloorPlan &floor, const PerTickSettings &motion, const Body &body,
                          Vec2 place) {
    const auto avoidance = reciprocal_avoidance(motion);
    const float thickness = motion.scaled(border_gap_mm);
    const Vec2 around = body.half_extents + most_wall_gap(floor, motion);
    float walls = 0;
    for (const auto id : floor.border_index().query({place - around, place + around}))
        walls = std::max(walls, kept_free(border_agent(id, floor.borders()[id], thickness), avoidance));
    return thickness + walls +
           kept_free({.position = place,
                      .radius = bounding_radius(body),
                      .cooperative = false,
                      .half_extents = body.half_extents},
                     avoidance);
}
}

std::optional<Vec2> resting_place(const FloorPlan &floor, const PerTickSettings &motion, const Body &body,
                                  Vec2 target) {
    const float gap =
        guaranteed_avoidance(motion.settings) ? guaranteed_wall_gap(floor, motion, body, target) : 0;
    return fitting_point(floor.grid(), target, body.half_extents + Vec2{gap, gap});
}

Vec2 trip_end(const FloorPlan &floor, const PerTickSettings &motion, const Body &body, Vec2 destination) {
    if (!guaranteed_avoidance(motion.settings) ||
        floor.grid().clear(destination, destination, body.half_extents + most_wall_gap(floor, motion)))
        return destination;
    return resting_place(floor, motion, body, destination).value_or(destination);
}

bool cooperates(const Fleet &fleet, const kinetra::Body &body, std::size_t id) {
    return body.motion != Motion::fixed && !fleet.movers[id].coordination.junction_waiting &&
           !fleet.movers[id].coordination.corridor_waiting;
}

std::span<const kinetra::AvoidanceAgent> MoverSteering::guarded_agents(const Surroundings &around,
                                                                       const PerTickSettings &motion) {
    guarded_agents_.assign(around.agents.begin(), around.agents.end());
    for (std::size_t k = 0; k < around.border_ids.size(); ++k)
        guarded_agents_.push_back(
            border_agent(around.border_ids[k], around.edges[k], motion.scaled(border_gap_mm)));
    return guarded_agents_;
}

namespace {
Steering steer_settings(const PerTickSettings &motion, bool arrival, float arrival_radius) {
    Steering settings;
    settings.max_speed = motion.speed;
    settings.max_acceleration = motion.acceleration_limit;
    settings.response_time = motion.response_time;
    settings.relaxation = motion.relaxation();
    settings.step = 1;
    settings.slow_radius = arrival ? arrival_radius : motion.scaled(3);
    settings.final_target = arrival;
    settings.stop_radius = motion.scaled(0.01f);
    settings.lookahead = motion.horizon;
    settings.clearance = motion.scaled(clearance_mm);
    settings.rectangular_clearance = true;
    settings.travel_speed = motion.travel_speed;
    settings.avoidance = SteerAvoidance::bounded_escape;
    settings.tolerances = motion.tolerances();
    return settings;
}
}

bool MoverSteering::steer_as(const ImprovedSteering &, Call &call) {
    collision_force(call);
    auto &m = call.m;
    const auto &read = call.read;
    const auto &around = read.around;
    const auto settings = steer_settings(read.motion, read.arrival, call.settings.arrival_radius);
    const std::span<const kinetra::Segment> walls(around.edges);
    if (call.aids) {
        const auto steered = kinetra::steer_forces(call.agent, read.target, around.neighbors, settings, walls,
                                                   around.neighbor_goals);
        m.forces.acceleration = steered.acceleration;
        call.aids->wanted = steered.desired;
        if (steered.encounter)
            call.aids->encounter =
                encounter(*steered.encounter, around.neighbor_ids[steered.encounter->neighbor]);
    } else {
        m.forces.acceleration =
            kinetra::steer(call.agent, read.target, around.neighbors, settings, walls, around.neighbor_goals);
    }
    constrain(call);
    return false;
}

bool MoverSteering::steer_as(const ExperimentalRvoSteering &, Call &call) {
    collision_force(call);
    const auto &read = call.read;
    const auto &motion = read.motion;
    const TangentSteering defaults;
    call.m.forces.acceleration =
        tangent_steer(read.body, read.target, plain_neighbors(read.around), motion.speed,
                      motion.acceleration_limit, motion.horizon, read.arrival, motion.response_time,
                      {.push_gain = defaults.push_gain / motion.length_scale,
                       .degenerate_distance = defaults.degenerate_distance,
                       .min_slow_radius = motion.scaled(defaults.min_slow_radius),
                       .tolerances = motion.tolerances()});
    constrain(call);
    return false;
}

bool MoverSteering::steer_as(const ReciprocalSteering &, Call &call) {
    collision_force(call);
    auto &m = call.m;
    const auto &read = call.read;
    const auto &motion = read.motion;
    const Body &start = read.start;
    auto settings = steer_settings(motion, read.arrival, call.settings.arrival_radius);
    settings.relaxation = kinetra::Relaxation::linear;
    settings.response_time = motion.linear_response_time();
    const AvoidanceSettings avoidance = reciprocal_avoidance(motion);
    const bool guaranteed = avoidance.guarantee == AvoidanceGuarantee::hard;
    if (call.aids) {
        const auto seek = kinetra::steer_forces(start, read.target, {}, settings);
        m.forces.seek = seek.acceleration;
        call.aids->wanted = seek.desired;
    } else {
        m.forces.seek = kinetra::steer(start, read.target, {}, settings);
    }
    const auto &around = read.around;
    const Vec2 seek = guaranteed ? constrain_borders(call.agent, m.forces.seek, around.edges, call.settings)
                                 : m.forces.seek;
    const auto preferred = start.velocity + seek;
    const kinetra::AvoidanceAgent self{call.index, start.position,    start.velocity, bounding_radius(start),
                                       true,       start.half_extents};
    auto result = avoid_collisions(self, preferred,
                                   guaranteed ? guarded_agents(around, motion)
                                              : std::span<const kinetra::AvoidanceAgent>(around.agents),
                                   1, avoidance);
    if (call.aids)
        if (const auto contact = kinetra::first_contact(self, around.agents, avoidance))
            call.aids->encounter = encounter(*contact, std::size_t(around.agents[contact->neighbor].id));
    m.forces.acceleration = result.acceleration;
    m.forces.predictive = result.acceleration - m.forces.seek;
    call.infeasible = !result.feasible;
    call.unguarded = result.unguarded > 0;
    call.bound_by = std::move(result.bound_by);
    if (guaranteed && length(m.forces.collision) == 0)
        m.forces.border = seek - m.forces.seek;
    else
        constrain(call);
    const float border_guard =
        rounding_guard(border_correction_epsilons, std::max(length(m.forces.acceleration),
                                                            length(m.forces.acceleration - m.forces.border)));
    return !result.feasible || length(m.forces.collision) > 0 || length(m.forces.border) > border_guard;
}

void MoverSteering::constrain(Call &call) {
    auto &m = call.m;
    if (length(m.forces.collision) > 0)
        m.forces.acceleration = limited(m.forces.collision, call.read.motion.acceleration_limit);
    const auto acceleration = m.forces.acceleration;
    m.forces.acceleration =
        constrain_borders(call.agent, acceleration, call.read.around.edges, call.settings);
    m.forces.border = m.forces.acceleration - acceleration;
}

const std::vector<Body> &MoverSteering::plain_neighbors(const Surroundings &around) {
    plain_neighbors_.clear();
    for (const auto &neighbor : around.neighbors)
        plain_neighbors_.push_back(neighbor.body());
    return plain_neighbors_;
}
}
